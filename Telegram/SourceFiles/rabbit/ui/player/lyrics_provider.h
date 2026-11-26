/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#pragma once

#include "base/basic_types.h"
#include <QtCore/QString>
#include <vector>

namespace Rabbit::Player {

struct LyricLine {
	crl::time timeMs = 0;
	QString text;
};

struct LyricsData {
	std::vector<LyricLine> lines;
	bool isSynced = false;
	bool isInstrumental = false;
	bool found = false;
	QString source;
};

[[nodiscard]] std::vector<LyricLine> ParseLrcLyrics(const QString &lrc);
[[nodiscard]] std::vector<LyricLine> ParsePlainLyrics(const QString &plain);

void FetchLyrics(
	const QString &title,
	const QString &performer,
	const QString &album,
	int durationSeconds,
	Fn<void(LyricsData)> callback,
	bool forceRefresh = false);

} // namespace Rabbit::Player
