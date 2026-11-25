/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#pragma once

#include <QtGui/QColor>
#include <QtGui/QImage>
#include <rpl/producer.h>

class DocumentData;

namespace Rabbit::Player {

struct CoverTheme {
	QColor backgroundTop;
	QColor backgroundBottom;
	QColor text;
	QColor textSecondary;
	QColor accent;
	QColor accentSecondary;
	QColor buttonBg;
	QColor buttonBgOver;
	QColor outline;
	QColor playPauseFg;
	bool valid = false;

	bool operator==(const CoverTheme &other) const = default;
};

[[nodiscard]] CoverTheme GenerateCoverTheme(const QImage &image, bool isDark);
[[nodiscard]] CoverTheme InterpolateTheme(const CoverTheme &from, const CoverTheme &to, float64 progress);
[[nodiscard]] CoverTheme DefaultCoverTheme();

void SetCurrentCoverTheme(const CoverTheme &theme);
[[nodiscard]] CoverTheme CurrentCoverTheme();
[[nodiscard]] rpl::producer<CoverTheme> CurrentCoverThemeValue();

struct EmbeddedMetadata {
	QImage cover;
	QString album;
	QString title;
	QString performer;
};

void ExtractEmbeddedMetadata(
	not_null<DocumentData*> document,
	Fn<void(EmbeddedMetadata)> callback);

void ExtractEmbeddedCover(
	not_null<DocumentData*> document,
	Fn<void(QImage)> callback);

void PaintDefaultCoverIcon(
	QPainter &p,
	const QRect &rect,
	const QColor &color,
	float64 scale = 0.46);

[[nodiscard]] QImage PrepareCoverImage(
	const QImage &source,
	QSize targetSize,
	int dpr);

} // namespace Rabbit::Player
