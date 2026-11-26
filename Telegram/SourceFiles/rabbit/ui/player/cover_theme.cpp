/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#include "rabbit/ui/player/cover_theme.h"

#include "ui/effects/animations.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_session.h"
#include "main/main_session.h"
#include "core/file_location.h"
#include "media/audio/media_audio.h"
#include "ui/chat/attach/attach_prepare.h"
#include "styles/style_window.h"
#include "styles/style_basic.h"
#include <rpl/variable.h>
#include <QtCore/QFileInfo>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace Rabbit::Player {
namespace {

rpl::variable<CoverTheme> &CurrentThemeVariable() {
	static rpl::variable<CoverTheme> stream;
	return stream;
}

} // namespace

CoverTheme GenerateCoverTheme(const QImage &image, bool isDark) {
	if (image.isNull()) {
		return CoverTheme();
	}

	const auto scaled = image.scaled(48, 48, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	if (scaled.isNull()) {
		return CoverTheme();
	}

	struct Bucket {
		float64 totalR = 0;
		float64 totalG = 0;
		float64 totalB = 0;
		float64 weight = 0;
	};

	constexpr int kHueBuckets = 16;
	Bucket buckets[kHueBuckets];
	float64 maxWeight = 0;
	int bestBucket = -1;

	for (int y = 0; y < scaled.height(); ++y) {
		const auto line = reinterpret_cast<const QRgb*>(scaled.constScanLine(y));
		for (int x = 0; x < scaled.width(); ++x) {
			const auto rgb = line[x];
			if (qAlpha(rgb) < 128) {
				continue;
			}
			const auto color = QColor::fromRgb(rgb);
			const auto h = color.hsvHueF();
			const auto s = color.hsvSaturationF();
			const auto v = color.valueF();

			// Skip near-black, near-white, or desaturated/muddy pixels for dominant hue selection.
			if (v < 0.16 || v > 0.94 || s < 0.22) {
				continue;
			}

			// Score: strongly prefer saturated and clean vibrant colors.
			const auto weight = (s * s) * (1.0 - std::abs(v - 0.55));
			const auto bucketIdx = std::clamp(static_cast<int>(h * kHueBuckets), 0, kHueBuckets - 1);
			buckets[bucketIdx].totalR += color.redF() * weight;
			buckets[bucketIdx].totalG += color.greenF() * weight;
			buckets[bucketIdx].totalB += color.blueF() * weight;
			buckets[bucketIdx].weight += weight;

			if (buckets[bucketIdx].weight > maxWeight) {
				maxWeight = buckets[bucketIdx].weight;
				bestBucket = bucketIdx;
			}
		}
	}

	QColor baseColor;
	if (bestBucket >= 0 && maxWeight > 0) {
		const auto &b = buckets[bestBucket];
		baseColor = QColor::fromRgbF(
			std::clamp(b.totalR / b.weight, 0.0, 1.0),
			std::clamp(b.totalG / b.weight, 0.0, 1.0),
			std::clamp(b.totalB / b.weight, 0.0, 1.0));
	} else {
		// Fallback: average color of the image
		int64 r = 0, g = 0, b = 0, count = 0;
		for (int y = 0; y < scaled.height(); ++y) {
			const auto line = reinterpret_cast<const QRgb*>(scaled.constScanLine(y));
			for (int x = 0; x < scaled.width(); ++x) {
				if (qAlpha(line[x]) >= 128) {
					r += qRed(line[x]);
					g += qGreen(line[x]);
					b += qBlue(line[x]);
					++count;
				}
			}
		}
		if (count > 0) {
			baseColor = QColor(r / count, g / count, b / count);
		} else {
			baseColor = QColor(60, 60, 80);
		}
	}

	const auto h = baseColor.hslHue();
	const auto s = baseColor.hslSaturation();

	// Pick up to 2 secondary hues from other buckets for a rich 3-color non-accent background.
	int h2 = -1;
	int h3 = -1;
	float64 w2 = 0;
	float64 w3 = 0;
	for (int i = 0; i < kHueBuckets; ++i) {
		if (i == bestBucket || buckets[i].weight <= 0) {
			continue;
		}
		const auto &b = buckets[i];
		const auto c = QColor::fromRgbF(
			std::clamp(b.totalR / b.weight, 0.0, 1.0),
			std::clamp(b.totalG / b.weight, 0.0, 1.0),
			std::clamp(b.totalB / b.weight, 0.0, 1.0));
		const auto ch = c.hslHue();
		if (b.weight > w2) {
			w3 = w2;
			h3 = h2;
			w2 = b.weight;
			h2 = ch;
		} else if (b.weight > w3) {
			w3 = b.weight;
			h3 = ch;
		}
	}
	const auto baseHue = (h >= 0) ? h : 220;
	const auto hue2 = (h2 >= 0) ? h2 : ((baseHue + 32) % 360);
	const auto hue3 = (h3 >= 0) ? h3 : ((baseHue + 330) % 360);

	CoverTheme theme;
	theme.valid = true;

	if (isDark) {
		theme.backgroundTop = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 0.45), 22, 110),
			24);
		theme.backgroundBottom = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 0.35), 16, 85),
			14);
		theme.bgColor1 = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 0.55), 30, 120),
			32);
		theme.bgColor2 = QColor::fromHsl(
			hue2,
			std::clamp(static_cast<int>(s * 0.50), 26, 110),
			28);
		theme.bgColor3 = QColor::fromHsl(
			hue3,
			std::clamp(static_cast<int>(s * 0.48), 24, 105),
			24);
		theme.accent = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 1.2), 160, 255),
			140);
		theme.accentSecondary = QColor::fromHsl(
			hue2,
			std::clamp(static_cast<int>(s * 0.9), 110, 210),
			165);
		theme.text = QColor(255, 255, 255);
		theme.textSecondary = QColor(255, 255, 255, 185);
		theme.buttonBg = anim::color(QColor(255, 255, 255, 30), theme.bgColor1, 0.16);
		theme.buttonBgOver = anim::color(QColor(255, 255, 255, 52), theme.bgColor1, 0.16);
		theme.outline = QColor(255, 255, 255, 75);
		theme.playPauseFg = ((0.299 * theme.accent.red() + 0.587 * theme.accent.green() + 0.114 * theme.accent.blue()) > 142.0)
			? QColor(20, 20, 25)
			: QColor(255, 255, 255);
	} else {
		theme.backgroundTop = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 0.40), 20, 100),
			236);
		theme.backgroundBottom = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 0.30), 15, 80),
			246);
		theme.bgColor1 = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 0.48), 28, 120),
			224);
		theme.bgColor2 = QColor::fromHsl(
			hue2,
			std::clamp(static_cast<int>(s * 0.42), 24, 110),
			228);
		theme.bgColor3 = QColor::fromHsl(
			hue3,
			std::clamp(static_cast<int>(s * 0.40), 22, 105),
			232);
		theme.accent = QColor::fromHsl(
			baseHue,
			std::clamp(static_cast<int>(s * 1.1), 160, 255),
			110);
		theme.accentSecondary = QColor::fromHsl(
			hue2,
			std::clamp(static_cast<int>(s * 0.9), 110, 210),
			95);
		theme.text = QColor(20, 20, 25);
		theme.textSecondary = QColor(20, 20, 25, 175);
		theme.buttonBg = anim::color(QColor(0, 0, 0, 18), theme.bgColor1, 0.12);
		theme.buttonBgOver = anim::color(QColor(0, 0, 0, 34), theme.bgColor1, 0.12);
		theme.outline = QColor(0, 0, 0, 60);
		theme.playPauseFg = ((0.299 * theme.accent.red() + 0.587 * theme.accent.green() + 0.114 * theme.accent.blue()) > 142.0)
			? QColor(20, 20, 25)
			: QColor(255, 255, 255);
	}

	return theme;
}

CoverTheme DefaultCoverTheme() {
	CoverTheme theme;
	theme.valid = true;
	theme.backgroundTop = st::windowBg->c;
	theme.backgroundBottom = st::windowBg->c;
	theme.bgColor1 = st::windowBg->c;
	theme.bgColor2 = st::windowBg->c;
	theme.bgColor3 = st::windowBg->c;
	theme.text = st::windowFg->c;
	theme.textSecondary = st::windowSubTextFg->c;
	theme.accent = st::activeButtonBg->c;
	theme.accentSecondary = st::windowFg->c;
	theme.buttonBg = st::windowBgOver->c;
	theme.buttonBgOver = anim::color(st::windowBgOver->c, st::windowFg->c, 0.10);
	theme.outline = st::windowSubTextFg->c;
	theme.playPauseFg = st::activeButtonFg->c;
	return theme;
}

CoverTheme InterpolateTheme(const CoverTheme &from, const CoverTheme &to, float64 progress) {
	if (!from.valid && !to.valid) {
		return CoverTheme();
	}
	const auto p = std::clamp(progress, 0.0, 1.0);
	if (p <= 0.0) {
		return from;
	} else if (p >= 1.0) {
		return to;
	}
	const auto realFrom = from.valid ? from : DefaultCoverTheme();
	const auto realTo = to.valid ? to : DefaultCoverTheme();
	return CoverTheme{
		.backgroundTop = anim::color(realFrom.backgroundTop, realTo.backgroundTop, p),
		.backgroundBottom = anim::color(realFrom.backgroundBottom, realTo.backgroundBottom, p),
		.bgColor1 = anim::color(
			realFrom.bgColor1.isValid() ? realFrom.bgColor1 : realFrom.backgroundTop,
			realTo.bgColor1.isValid() ? realTo.bgColor1 : realTo.backgroundTop,
			p),
		.bgColor2 = anim::color(
			realFrom.bgColor2.isValid() ? realFrom.bgColor2 : realFrom.backgroundBottom,
			realTo.bgColor2.isValid() ? realTo.bgColor2 : realTo.backgroundBottom,
			p),
		.bgColor3 = anim::color(
			realFrom.bgColor3.isValid() ? realFrom.bgColor3 : realFrom.backgroundBottom,
			realTo.bgColor3.isValid() ? realTo.bgColor3 : realTo.backgroundBottom,
			p),
		.text = anim::color(realFrom.text, realTo.text, p),
		.textSecondary = anim::color(realFrom.textSecondary, realTo.textSecondary, p),
		.accent = anim::color(realFrom.accent, realTo.accent, p),
		.accentSecondary = anim::color(realFrom.accentSecondary, realTo.accentSecondary, p),
		.buttonBg = anim::color(realFrom.buttonBg, realTo.buttonBg, p),
		.buttonBgOver = anim::color(realFrom.buttonBgOver, realTo.buttonBgOver, p),
		.outline = anim::color(realFrom.outline, realTo.outline, p),
		.playPauseFg = anim::color(
			realFrom.playPauseFg.isValid() ? realFrom.playPauseFg : realFrom.text,
			realTo.playPauseFg.isValid() ? realTo.playPauseFg : realTo.text,
			p),
		.valid = true,
	};
}

void SetCurrentCoverTheme(const CoverTheme &theme) {
	CurrentThemeVariable() = theme;
}

CoverTheme CurrentCoverTheme() {
	return CurrentThemeVariable().current();
}

rpl::producer<CoverTheme> CurrentCoverThemeValue() {
	return CurrentThemeVariable().value();
}

void ExtractEmbeddedMetadata(
		not_null<DocumentData*> document,
		Fn<void(EmbeddedMetadata)> callback) {
	const auto guard = base::make_weak(&document->session());
	const auto &loc = document->location(true);
	if (loc.accessEnable()) {
		const auto path = loc.name();
		if (!path.isEmpty() && QFileInfo::exists(path)) {
			crl::async([=, callback = std::move(callback)] {
				auto info = Media::Player::PrepareForSending(path, QByteArray());
				if (const auto song = std::get_if<Ui::PreparedFileInformation::Song>(&info.media)) {
					EmbeddedMetadata meta{
						.cover = song->cover,
						.album = song->album,
						.title = song->title,
						.performer = song->performer,
					};
					crl::on_main(guard, [=, meta = std::move(meta)]() mutable {
						callback(std::move(meta));
					});
					return;
				}
				crl::on_main(guard, [=] {
					callback(EmbeddedMetadata());
				});
			});
			return;
		}
	}
	if (const auto media = document->activeMediaView()) {
		const auto bytes = media->bytes();
		if (!bytes.isEmpty()) {
			crl::async([=, callback = std::move(callback), bytes = bytes] {
				auto info = Media::Player::PrepareForSending(QString(), bytes);
				if (const auto song = std::get_if<Ui::PreparedFileInformation::Song>(&info.media)) {
					EmbeddedMetadata meta{
						.cover = song->cover,
						.album = song->album,
						.title = song->title,
						.performer = song->performer,
					};
					crl::on_main(guard, [=, meta = std::move(meta)]() mutable {
						callback(std::move(meta));
					});
					return;
				}
				crl::on_main(guard, [=] {
					callback(EmbeddedMetadata());
				});
			});
			return;
		}
	}
	document->owner().cache().get(document->cacheKey(), [=, callback = std::move(callback)](QByteArray data) {
		if (data.isEmpty()) {
			crl::on_main(guard, [callback = std::move(callback)] {
				callback(EmbeddedMetadata());
			});
			return;
		}
		crl::async([=, data = std::move(data), callback = std::move(callback)]() mutable {
			auto info = Media::Player::PrepareForSending(QString(), data);
			if (const auto song = std::get_if<Ui::PreparedFileInformation::Song>(&info.media)) {
				EmbeddedMetadata meta{
					.cover = song->cover,
					.album = song->album,
					.title = song->title,
					.performer = song->performer,
				};
				crl::on_main(guard, [=, meta = std::move(meta)]() mutable {
					callback(std::move(meta));
				});
				return;
			}
			crl::on_main(guard, [=] {
				callback(EmbeddedMetadata());
			});
		});
	});
}

void ExtractEmbeddedCover(
		not_null<DocumentData*> document,
		Fn<void(QImage)> callback) {
	ExtractEmbeddedMetadata(document, [callback = std::move(callback)](EmbeddedMetadata meta) {
		callback(std::move(meta.cover));
	});
}

QImage PrepareCoverImage(
		const QImage &source,
		QSize targetSize,
		int dpr) {
	if (source.isNull() || targetSize.isEmpty()) {
		return QImage();
	}
	const auto factor = std::max(1, dpr);
	const auto pixelSize = targetSize * factor;
	auto scaled = source.scaled(
		pixelSize,
		Qt::KeepAspectRatioByExpanding,
		Qt::SmoothTransformation);
	if (scaled.isNull()) {
		return QImage();
	}
	if (scaled.size() != pixelSize) {
		const auto x = std::max(0, (scaled.width() - pixelSize.width()) / 2);
		const auto y = std::max(0, (scaled.height() - pixelSize.height()) / 2);
		scaled = scaled.copy(x, y, pixelSize.width(), pixelSize.height());
	}
	scaled.setDevicePixelRatio(factor);
	return scaled;
}

namespace {

std::atomic<float> GlobalAudioBass{ 0.0f };
std::atomic<float> GlobalAudioEnergy{ 0.0f };
std::atomic<int64> GlobalAudioTimestamp{ 0 };

} // namespace

void UpdateAudioReactiveLevels(float bass, float energy) {
	GlobalAudioBass.store(std::clamp(bass, 0.0f, 1.0f), std::memory_order_relaxed);
	GlobalAudioEnergy.store(std::clamp(energy, 0.0f, 1.0f), std::memory_order_relaxed);
	GlobalAudioTimestamp.store(crl::now(), std::memory_order_relaxed);
}

AudioReactiveLevels GetAudioReactiveLevels() {
	return {
		.bass = GlobalAudioBass.load(std::memory_order_relaxed),
		.energy = GlobalAudioEnergy.load(std::memory_order_relaxed),
		.timestamp = GlobalAudioTimestamp.load(std::memory_order_relaxed),
	};
}

} // namespace Rabbit::Player
