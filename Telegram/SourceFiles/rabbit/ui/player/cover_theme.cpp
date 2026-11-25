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
#include <QtGui/QPainter>
#include <QtSvg/QSvgRenderer>
#include <algorithm>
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

	CoverTheme theme;
	theme.valid = true;

	if (isDark) {
		theme.backgroundTop = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 0.45), 20, 120),
			24);
		theme.backgroundBottom = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 0.35), 15, 90),
			13);
		theme.accent = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 1.2), 160, 255),
			155);
		theme.accentSecondary = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 0.9), 120, 220),
			180);
		theme.text = QColor(255, 255, 255);
		theme.textSecondary = QColor(255, 255, 255, 185);
		theme.buttonBg = QColor(255, 255, 255, 36);
		theme.buttonBgOver = QColor(255, 255, 255, 60);
		theme.outline = QColor(255, 255, 255, 80);
		theme.playPauseFg = QColor(255, 255, 255);
	} else {
		theme.backgroundTop = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 0.40), 20, 100),
			238);
		theme.backgroundBottom = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 0.30), 15, 80),
			248);
		theme.accent = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 1.1), 160, 255),
			110);
		theme.accentSecondary = QColor::fromHsl(
			h >= 0 ? h : 220,
			std::clamp(static_cast<int>(s * 0.9), 120, 220),
			85);
		theme.text = QColor(20, 20, 25);
		theme.textSecondary = QColor(20, 20, 25, 175);
		theme.buttonBg = QColor(0, 0, 0, 18);
		theme.buttonBgOver = QColor(0, 0, 0, 36);
		theme.outline = QColor(0, 0, 0, 60);
		theme.playPauseFg = (theme.accent.lightness() < 140) ? QColor(255, 255, 255) : QColor(20, 20, 25);
	}

	return theme;
}

CoverTheme DefaultCoverTheme() {
	CoverTheme theme;
	theme.valid = true;
	theme.backgroundTop = st::windowBg->c;
	theme.backgroundBottom = st::windowBg->c;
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

void PaintDefaultCoverIcon(
		QPainter &p,
		const QRect &rect,
		const QColor &color,
		float64 scale) {
	if (rect.isEmpty() || !color.isValid() || color.alpha() == 0) {
		return;
	}
	const auto fill = QStringLiteral("rgba(%1,%2,%3,%4)")
		.arg(color.red())
		.arg(color.green())
		.arg(color.blue())
		.arg(QString::number(color.alphaF(), 'f', 3));
	const auto svg = QStringLiteral(
		"<svg width=\"24\" height=\"24\" viewBox=\"0 0 24 24\" fill=\"none\" xmlns=\"http://www.w3.org/2000/svg\">"
		"<path d=\"M10.0909 11.9629L19.3636 8.63087V14.1707C18.8126 13.8538 18.1574 13.67 17.4545 13.67"
		"C15.4964 13.67 13.9091 15.096 13.9091 16.855C13.9091 18.614 15.4964 20.04 17.4545 20.04"
		"C19.4126 20.04 21 18.614 21 16.855C21 16.855 21 16.8551 21 16.855L21 7.49236"
		"C21 6.37238 21 5.4331 20.9123 4.68472C20.8999 4.57895 20.8852 4.4738 20.869 4.37569"
		"C20.7845 3.86441 20.6352 3.38745 20.347 2.98917C20.2028 2.79002 20.024 2.61055 19.8012 2.45628"
		"C19.7594 2.42736 19.716 2.39932 19.6711 2.3722L19.6621 2.36679"
		"C18.8906 1.90553 18.0233 1.93852 17.1298 2.14305C16.2657 2.34086 15.1944 2.74368 13.8808 3.23763"
		"L11.5963 4.09656C10.9806 4.32806 10.4589 4.52419 10.0494 4.72734"
		"C9.61376 4.94348 9.23849 5.1984 8.95707 5.57828C8.67564 5.95817 8.55876 6.36756 8.50501 6.81203"
		"C8.4545 7.22978 8.45452 7.7378 8.45455 8.33743V16.1307C7.90347 15.8138 7.24835 15.63 6.54545 15.63"
		"C4.58735 15.63 3 17.056 3 18.815C3 20.574 4.58735 22 6.54545 22"
		"C8.50355 22 10.0909 20.574 10.0909 18.815C10.0909 18.815 10.0909 18.8151 10.0909 18.815"
		"L10.0909 11.9629Z\" fill=\"%1\"/>"
		"</svg>").arg(fill);

	QSvgRenderer renderer(svg.toUtf8());
	if (!renderer.isValid()) {
		return;
	}
	const auto side = std::max(12.0, std::min(rect.width(), rect.height()) * scale);
	const auto target = QRectF(
		rect.center().x() - side / 2.0 + 0.5,
		rect.center().y() - side / 2.0 + 0.5,
		side,
		side);
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	renderer.render(&p, target);
	p.restore();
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

} // namespace Rabbit::Player
