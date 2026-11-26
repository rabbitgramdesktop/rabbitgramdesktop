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
	QColor bgColor1;
	QColor bgColor2;
	QColor bgColor3;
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

[[nodiscard]] QImage PrepareCoverImage(
	const QImage &source,
	QSize targetSize,
	int dpr);

struct AudioReactiveLevels {
	float bass = 0.0f;
	float energy = 0.0f;
	crl::time timestamp = 0;
};

void UpdateAudioReactiveLevels(float bass, float energy);
[[nodiscard]] AudioReactiveLevels GetAudioReactiveLevels();

} // namespace Rabbit::Player
