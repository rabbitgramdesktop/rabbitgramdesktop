#!/usr/bin/env python3
# Bundle rabbitGram Desktop Linux release artifacts (.tar.xz and OTA update).
#
# Usage:
#   python scripts/bundle_linux.py                 Bundle all (release .tar.xz + OTA update)
#   python scripts/bundle_linux.py --no-archive    Skip .tar.xz archive
#   python scripts/bundle_linux.py --no-update     Skip OTA update package
#   python scripts/bundle_linux.py --no-strip      Do not strip binaries
#
# Environment Variables:
#   XZ_OPT      Options passed to xz compression (default: "-T0 -6")
#
# Requirements:
#   - Python 3.10+
#   - Completed build in cmake-build-release/bin or out/Release/ (rabbitGram)
#   - Packer binary for OTA updates
#   - strip utility (optional, enabled by default)

import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile
from dataclasses import dataclass
from datetime import date
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass


class SingleLineProgressBar:
    def __init__(self, total_steps: int, length: int = 25):
        self.total_steps = max(1, total_steps)
        self.current_step = 0
        self.sub_progress = 0.0
        self.length = length
        self.status_text = ""
        self._is_tty = sys.stdout.isatty() if hasattr(sys.stdout, "isatty") else False

    def update(self, step_index: int, sub_progress: float = 0.0, status: str = "") -> None:
        self.current_step = min(max(0, step_index), self.total_steps)
        self.sub_progress = min(max(0.0, sub_progress), 1.0)
        self.status_text = status

        overall_ratio = (self.current_step + self.sub_progress) / self.total_steps
        overall_ratio = min(max(0.0, overall_ratio), 1.0)
        percent = overall_ratio * 100.0

        if not self._is_tty:
            return

        cols = shutil.get_terminal_size((80, 24)).columns
        max_line_len = max(20, cols - 1)
        bar_len = max(10, min(self.length, (max_line_len // 4)))
        filled_len = int(bar_len * overall_ratio)

        try:
            bar = "█" * filled_len + "░" * (bar_len - filled_len)
            prefix = f"\r[{bar}] {percent:5.1f}% | "
        except UnicodeEncodeError:
            bar = "#" * filled_len + "-" * (bar_len - filled_len)
            prefix = f"\r[{bar}] {percent:5.1f}% | "

        avail_status_len = max_line_len - (len(prefix) - 1)
        if avail_status_len > 3 and len(self.status_text) > avail_status_len:
            truncated_status = self.status_text[: avail_status_len - 3] + "..."
        else:
            truncated_status = self.status_text[: max(0, avail_status_len)]

        full_output = prefix + truncated_status
        sys.stdout.write(full_output.ljust(max_line_len))
        sys.stdout.flush()

    def finish(self, message: str = "Linux release bundling completed successfully") -> None:
        self.current_step = self.total_steps
        self.sub_progress = 0.0
        self.update(self.total_steps, 0.0, message)
        if self._is_tty:
            sys.stdout.write("\n")
        else:
            print(f"Completed: {message}")
        sys.stdout.flush()


@dataclass
class VersionInfo:
    version_str: str
    version_num: str
    is_beta: bool
    index: str = ""


def parse_version(root: Path) -> VersionInfo:
    version_header = root / "Telegram" / "SourceFiles" / "core" / "version.h"
    data = version_header.read_text(encoding="utf-8")

    patterns = {
        "version_str": r'AppVersionStr = "(.*?)";',
        "version_num": r"AppVersion = (.*?);",
        "is_beta": r"AppBetaVersion = (.*?);",
    }
    results: dict[str, str] = {}
    for key, pattern in patterns.items():
        match = re.search(pattern, data)
        if not match:
            sys.exit(f"Failed to find {key} pattern in {version_header}")
        results[key] = match.group(1)

    info = VersionInfo(
        version_str=results["version_str"],
        version_num=results["version_num"],
        is_beta=results["is_beta"] == "true",
    )
    suffix = "-beta" if info.is_beta else ""
    info.index = f"{info.version_str}-{date.today().strftime('%d%m%Y')}{suffix}"
    return info


def format_size(size_bytes: int) -> str:
    if size_bytes >= 1024 * 1024:
        return f"{size_bytes / (1024 * 1024):.1f} MB"
    return f"{size_bytes / 1024:.1f} KB"


def strip_binary(binary_path: Path, pbar: SingleLineProgressBar, step_idx: int, ratio: float) -> None:
    strip_cmd = shutil.which("strip")
    if not strip_cmd:
        pbar.update(step_idx, ratio, f"strip not found, keeping original size for {binary_path.name}")
        return

    original_size = binary_path.stat().st_size
    pbar.update(step_idx, ratio, f"Stripping {binary_path.name} ({format_size(original_size)})...")
    res = subprocess.run([strip_cmd, "--strip-all", str(binary_path)], capture_output=True, text=True)
    if res.returncode == 0:
        new_size = binary_path.stat().st_size
        pbar.update(
            step_idx,
            ratio,
            f"Stripped {binary_path.name}: {format_size(original_size)} -> {format_size(new_size)}",
        )
    else:
        pbar.update(step_idx, ratio, f"Warning: strip returned {res.returncode}: {res.stderr.strip()}")


def create_tar_xz(source_dir: Path, output_file: Path, pbar: SingleLineProgressBar, step_idx: int) -> None:
    tar_cmd = shutil.which("tar")
    if tar_cmd:
        # Use system tar with multithreaded xz if available for speed and reliability
        pbar.update(step_idx, 0.2, f"Creating {output_file.name} using tar...")
        env = os.environ.copy()
        if "XZ_OPT" not in env:
            env["XZ_OPT"] = "-T0 -6"
        res = subprocess.run(
            [tar_cmd, "-cJf", str(output_file), source_dir.name],
            cwd=source_dir.parent,
            capture_output=True,
            text=True,
            env=env,
        )
        if res.returncode != 0:
            sys.exit(f"tar command failed: {res.stderr}")
    else:
        # Fallback to Python tarfile
        pbar.update(step_idx, 0.5, f"Packing {output_file.name} using python tarfile...")
        with tarfile.open(output_file, "w:xz") as tar:
            tar.add(source_dir, arcname=source_dir.name)


def find_release_dir(root: Path) -> Path:
    candidates = [
        root / "cmake-build-release" / "bin",
        root / "out" / "Release",
        root / "out" / "Debug",
        root / "cmake-build-debug" / "bin",
    ]
    for d in candidates:
        if (d / "rabbitGram").exists():
            return d
    return root / "cmake-build-release" / "bin"


def find_packer(root: Path, release_dir: Path) -> Path | None:
    candidates = [
        release_dir / "Packer",
        root / "cmake-build-release" / "bin" / "Packer",
        root / "out" / "Release" / "Packer",
        root / "cmake-build-debug" / "bin" / "Packer",
        root / "out" / "Debug" / "Packer",
    ]
    for p in candidates:
        if p.is_file() and os.access(p, os.X_OK):
            return p
    return None


def prepare_bundle_directory(
    root: Path,
    release_dir: Path,
    version: VersionInfo,
    do_strip: bool,
    pbar: SingleLineProgressBar,
    step_idx: int,
) -> tuple[Path, Path]:
    output_dir = release_dir / "releases" / f"rtgdrelease-{version.index}"
    output_dir.mkdir(parents=True, exist_ok=True)

    bundle_name = f"rabbitGram-linux-x64-{version.index}"
    staging_root = release_dir / "staging_linux"
    staging_dir = staging_root / bundle_name

    if staging_root.exists():
        shutil.rmtree(staging_root)
    staging_dir.mkdir(parents=True)

    # 1. Main executable
    pbar.update(step_idx, 0.1, "Copying rabbitGram executable...")
    src_bin = release_dir / "rabbitGram"
    if not src_bin.exists():
        sys.exit(
            f"Executable not found: {src_bin}\n"
            "Build target 'rabbitGram' in out/Release or cmake-build-release before running bundling script."
        )

    target_bin = staging_dir / "rabbitGram"
    shutil.copy2(src_bin, target_bin)
    target_bin.chmod(0o755)

    if do_strip:
        strip_binary(target_bin, pbar, step_idx, 0.25)

    # 2. Updater (if built)
    src_updater = release_dir / "Updater"
    if src_updater.exists():
        pbar.update(step_idx, 0.35, "Copying Updater executable...")
        target_updater = staging_dir / "Updater"
        shutil.copy2(src_updater, target_updater)
        target_updater.chmod(0o755)
        if do_strip:
            strip_binary(target_updater, pbar, step_idx, 0.45)

    # 3. Installer script
    pbar.update(step_idx, 0.55, "Adding install-rabbitgram.sh...")
    install_script = root / "install-rabbitgram.sh"
    if not install_script.exists():
        sys.exit(f"Error: Required installer script not found: {install_script}")
    target_install = staging_dir / "install-rabbitgram.sh"
    shutil.copy2(install_script, target_install)
    target_install.chmod(0o755)

    # 4. Icon assets for offline/portable installation
    pbar.update(step_idx, 0.7, "Packaging icons...")
    icons_staging = staging_dir / "icons"
    icons_staging.mkdir(parents=True, exist_ok=True)

    art_src = root / "Telegram" / "Resources" / "art"
    if art_src.exists():
        for size in [16, 32, 48, 64, 128, 256, 512]:
            icon_file = art_src / f"icon{size}.png"
            if icon_file.exists():
                shutil.copy2(icon_file, icons_staging / f"icon{size}.png")

    tray_src = root / "Telegram" / "Resources" / "icons"
    if tray_src.exists():
        tray_staging = icons_staging / "tray"
        tray_staging.mkdir(parents=True, exist_ok=True)
        for sym_svg in ["tray_monochrome.svg", "tray_monochrome_attention.svg", "tray_monochrome_mute.svg"]:
            f = tray_src / sym_svg
            if f.exists():
                shutil.copy2(f, tray_staging / sym_svg)

    # 5. README / instructions
    readme_text = f"""rabbitGram Desktop for Linux (x86_64)
Version: {version.version_str} ({version.index})

Quick Start:
1. Run directly (portable):
   ./rabbitGram

2. Install with application menu entry & tg:// link handler:
   ./install-rabbitgram.sh

3. System-wide install (requires root):
   sudo ./install-rabbitgram.sh --system

4. Clean uninstall:
   ./install-rabbitgram.sh --uninstall

Application Data:
- Session data (tdata) is stored in:
  ~/.local/share/rabbitGramDesktop/tdata
"""
    (staging_dir / "README.txt").write_text(readme_text, encoding="utf-8")

    pbar.update(step_idx, 1.0, f"Staging directory prepared ({bundle_name})")
    return staging_dir, output_dir


def bundle_update(
    root: Path,
    release_dir: Path,
    version: VersionInfo,
    stripped_bin: Path,
    output_dir: Path,
    pbar: SingleLineProgressBar,
    step_idx: int,
) -> None:
    pbar.update(step_idx, 0.1, "Locating Packer...")
    packer = find_packer(root, release_dir)
    if not packer:
        sys.exit(
            "Packer not found.\n"
            "Build target 'Packer' before bundling OTA updates, or pass --no-update."
        )

    output_dir.mkdir(parents=True, exist_ok=True)

    cmd = [
        str(packer),
        "-path",
        str(stripped_bin),
        "-version",
        version.version_num,
    ]
    if version.is_beta:
        cmd.append("-beta")

    pbar.update(step_idx, 0.3, f"Running Packer ({packer.name})...")
    result = subprocess.run(cmd, cwd=output_dir, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"Packer failed with exit code {result.returncode}:\n{result.stderr}\n{result.stdout}")

    pbar.update(step_idx, 0.8, "Verifying update package...")

    possible_dirs = [root, root / "scripts", Path.cwd()]
    for search_dir in possible_dirs:
        if not search_dir.exists() or search_dir.resolve() == output_dir.resolve():
            continue
        for item in search_dir.iterdir():
            if item.is_file() and item.name.startswith("tlinuxupd"):
                dest = output_dir / item.name
                shutil.move(str(item), str(dest))

    tupdate_files = [
        f for f in output_dir.iterdir()
        if f.is_file() and f.name.startswith("tlinuxupd")
    ]
    if not tupdate_files:
        sys.exit(f"Packer succeeded but no 'tlinuxupd*' update file was found in {output_dir}")

    pbar.update(
        step_idx,
        1.0,
        f"OTA update package created ({', '.join(f.name for f in tupdate_files)})",
    )


def bundle_linux(
    root: Path,
    version: VersionInfo,
    do_strip: bool,
    build_archive: bool,
    build_update: bool,
    pbar: SingleLineProgressBar,
) -> None:
    release_dir = find_release_dir(root)
    staging_dir, output_dir = prepare_bundle_directory(
        root=root,
        release_dir=release_dir,
        version=version,
        do_strip=do_strip,
        pbar=pbar,
        step_idx=0,
    )

    current_step = 1

    if build_archive:
        bundle_name = staging_dir.name
        tar_path = output_dir / f"{bundle_name}.tar.xz"
        pbar.update(current_step, 0.1, f"Creating {tar_path.name}...")
        create_tar_xz(staging_dir, tar_path, pbar, step_idx=current_step)
        pbar.update(current_step, 1.0, f"Archive created ({tar_path.name})")
        current_step += 1

    if build_update:
        bundle_update(
            root=root,
            release_dir=release_dir,
            version=version,
            stripped_bin=staging_dir / "rabbitGram",
            output_dir=output_dir,
            pbar=pbar,
            step_idx=current_step,
        )
        current_step += 1

    # Cleanup staging directory
    shutil.rmtree(staging_dir.parent, ignore_errors=True)
    pbar.update(pbar.total_steps, 1.0, f"Artifacts created in {output_dir.relative_to(root)}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Bundle rabbitGram Desktop Linux release artifacts.")
    parser.add_argument(
        "--no-strip",
        action="store_true",
        help="Do not strip binary debugging symbols (not recommended for distribution)",
    )
    parser.add_argument(
        "--no-archive",
        "--no-portable",
        dest="no_archive",
        action="store_true",
        help="Skip release .tar.xz archive creation",
    )
    parser.add_argument(
        "--no-update",
        action="store_true",
        help="Skip OTA update package (tlinuxupd) creation",
    )
    # Cross-platform dispatcher compatibility flags (ignored on Linux)
    parser.add_argument("--no-installer", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()

    root = Path(__file__).resolve().parent.parent
    version = parse_version(root)

    if args.no_archive and args.no_update:
        print("Both archive and update packaging skipped. Nothing to do.")
        return

    steps_count = 1  # Step 0: staging preparation
    if not args.no_archive:
        steps_count += 1
    if not args.no_update:
        steps_count += 1

    pbar = SingleLineProgressBar(total_steps=steps_count, length=30)
    pbar.update(0, 0.0, f"Starting Linux release bundle for v{version.version_str} ({version.index})...")

    bundle_linux(
        root=root,
        version=version,
        do_strip=not args.no_strip,
        build_archive=not args.no_archive,
        build_update=not args.no_update,
        pbar=pbar,
    )

    pbar.finish(f"Linux release bundle complete for v{version.version_str} ({version.index})")


if __name__ == "__main__":
    main()
