/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#include "rabbit/ui/player/lyrics_provider.h"

#include "base/flat_map.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>
#include <cmath>
#include <ranges>

namespace Rabbit::Player {
namespace {

QNetworkAccessManager &SharedNetworkManager() {
	static QNetworkAccessManager manager;
	return manager;
}

base::flat_map<QString, LyricsData> &LyricsCache() {
	static base::flat_map<QString, LyricsData> cache;
	return cache;
}

[[nodiscard]] QString MakeCacheKey(
		const QString &artist,
		const QString &title,
		int durationSeconds) {
	return artist.toLower().trimmed()
		+ u"|"_q
		+ title.toLower().trimmed()
		+ u"|"_q
		+ QString::number(durationSeconds);
}

[[nodiscard]] std::pair<QString, QString> NormalizeArtistAndTitle(
		const QString &rawTitle,
		const QString &rawPerformer) {
	auto title = rawTitle.trimmed();
	auto artist = rawPerformer.trimmed();

	if (artist.isEmpty()) {
		const auto sep = title.indexOf(u" - "_q);
		if (sep > 0) {
			artist = title.left(sep).trimmed();
			title = title.mid(sep + 3).trimmed();
		}
	}

	// Strip common "(feat. ...)" / "[Official Audio]" noise only if needed?
	// Keep it gentle: strip bracketed suffixes like [Explicit] or (Official Video)
	// only as a fallback in search, not on primary lookup.
	return { artist, title };
}

[[nodiscard]] LyricsData ParseLyricsJsonObject(const QJsonObject &obj) {
	LyricsData data;
	if (obj.value(u"instrumental"_q).toBool(false)) {
		data.found = true;
		data.isInstrumental = true;
		data.source = u"LRCLIB"_q;
		return data;
	}

	const auto synced = obj.value(u"syncedLyrics"_q).toString();
	if (!synced.trimmed().isEmpty()) {
		data.lines = ParseLrcLyrics(synced);
		if (!data.lines.empty()) {
			data.found = true;
			data.isSynced = true;
			data.source = u"LRCLIB"_q;
			return data;
		}
	}

	const auto plain = obj.value(u"plainLyrics"_q).toString();
	if (!plain.trimmed().isEmpty()) {
		data.lines = ParsePlainLyrics(plain);
		if (!data.lines.empty()) {
			data.found = true;
			data.isSynced = false;
			data.source = u"LRCLIB"_q;
			return data;
		}
	}

	return data;
}

void SearchLyricsFallback(
		const QString &cacheKey,
		const QString &artist,
		const QString &title,
		int durationSeconds,
		Fn<void(LyricsData)> callback) {
	QUrl url(u"https://lrclib.net/api/search"_q);
	QUrlQuery query;
	if (!artist.isEmpty() && !title.isEmpty()) {
		query.addQueryItem(u"artist_name"_q, artist);
		query.addQueryItem(u"track_name"_q, title);
	} else {
		query.addQueryItem(u"q"_q, !title.isEmpty() ? title : artist);
	}
	url.setQuery(query);

	QNetworkRequest req(url);
	req.setRawHeader("User-Agent", "rabbitGram Desktop (https://github.com/rabbitgramdesktop/rabbitgramdesktop)");
	req.setTransferTimeout(10000);

	const auto reply = SharedNetworkManager().get(req);
	QObject::connect(reply, &QNetworkReply::finished, [=, callback = std::move(callback)]() mutable {
		reply->deleteLater();
		LyricsData best;
		if (reply->error() == QNetworkReply::NoError) {
			const auto doc = QJsonDocument::fromJson(reply->readAll());
			if (doc.isArray()) {
				const auto arr = doc.array();
				int bestScore = -1;
				int bestDurDiff = 1000000;
				for (const auto &val : arr) {
					if (!val.isObject()) {
						continue;
					}
					const auto obj = val.toObject();
					const auto candidate = ParseLyricsJsonObject(obj);
					if (!candidate.found) {
						continue;
					}
					const auto dur = qRound(obj.value(u"duration"_q).toDouble(0));
					const auto durDiff = (durationSeconds > 0 && dur > 0)
						? std::abs(dur - durationSeconds)
						: 0;
					// Prefer synced lyrics, and among them closest duration.
					const auto score = candidate.isSynced ? 2 : 1;
					if (score > bestScore
						|| (score == bestScore && durDiff < bestDurDiff)) {
						best = candidate;
						bestScore = score;
						bestDurDiff = durDiff;
					}
				}
			}
		}
		LyricsCache()[cacheKey] = best;
		callback(std::move(best));
	});
}

} // namespace

std::vector<LyricLine> ParseLrcLyrics(const QString &lrc) {
	std::vector<LyricLine> result;
	static const QRegularExpression kTimeTag(
		u"\\[(\\d{1,3}):(\\d{2})(?:\\.(\\d{1,3}))?\\]"_q);

	const auto rawLines = lrc.split(QChar('\n'));
	for (const auto &rawLine : rawLines) {
		auto it = kTimeTag.globalMatch(rawLine);
		std::vector<crl::time> times;
		int lastEnd = 0;
		while (it.hasNext()) {
			const auto m = it.next();
			const auto mins = m.captured(1).toLongLong();
			const auto secs = m.captured(2).toLongLong();
			const auto fracStr = m.captured(3);
			crl::time ms = 0;
			if (!fracStr.isEmpty()) {
				if (fracStr.size() == 1) {
					ms = fracStr.toLongLong() * 100;
				} else if (fracStr.size() == 2) {
					ms = fracStr.toLongLong() * 10;
				} else {
					ms = fracStr.left(3).toLongLong();
				}
			}
			times.push_back((mins * 60 + secs) * 1000 + ms);
			lastEnd = m.capturedEnd();
		}
		if (times.empty()) {
			continue;
		}
		const auto text = rawLine.mid(lastEnd).trimmed();
		for (const auto timeMs : times) {
			if (!text.isEmpty()) {
				result.push_back({ timeMs, text });
			}
		}
	}

	std::ranges::stable_sort(result, [](const LyricLine &a, const LyricLine &b) {
		return a.timeMs < b.timeMs;
	});
	return result;
}

std::vector<LyricLine> ParsePlainLyrics(const QString &plain) {
	std::vector<LyricLine> result;
	const auto rawLines = plain.split(QChar('\n'));
	for (const auto &rawLine : rawLines) {
		const auto trimmed = rawLine.trimmed();
		if (!trimmed.isEmpty()) {
			result.push_back({ 0, trimmed });
		}
	}
	return result;
}

void FetchLyrics(
		const QString &title,
		const QString &performer,
		const QString &album,
		int durationSeconds,
		Fn<void(LyricsData)> callback,
		bool forceRefresh) {
	const auto [normArtist, normTitle] = NormalizeArtistAndTitle(title, performer);
	if (normTitle.isEmpty() && normArtist.isEmpty()) {
		callback(LyricsData());
		return;
	}

	const auto cacheKey = MakeCacheKey(normArtist, normTitle, durationSeconds);
	auto &cache = LyricsCache();
	if (!forceRefresh) {
		if (const auto it = cache.find(cacheKey); it != cache.end()) {
			callback(it->second);
			return;
		}
	} else {
		cache.erase(cacheKey);
	}

	if (normArtist.isEmpty()) {
		SearchLyricsFallback(
			cacheKey,
			normArtist,
			normTitle,
			durationSeconds,
			std::move(callback));
		return;
	}

	QUrl url(u"https://lrclib.net/api/get"_q);
	QUrlQuery query;
	query.addQueryItem(u"artist_name"_q, normArtist);
	query.addQueryItem(u"track_name"_q, normTitle);
	if (!album.trimmed().isEmpty()) {
		query.addQueryItem(u"album_name"_q, album.trimmed());
	}
	if (durationSeconds > 0) {
		query.addQueryItem(u"duration"_q, QString::number(durationSeconds));
	}
	url.setQuery(query);

	QNetworkRequest req(url);
	req.setRawHeader("User-Agent", "rabbitGram Desktop (https://github.com/rabbitgramdesktop/rabbitgramdesktop)");
	req.setTransferTimeout(10000);

	const auto reply = SharedNetworkManager().get(req);
	QObject::connect(reply, &QNetworkReply::finished, [=, callback = std::move(callback)]() mutable {
		reply->deleteLater();
		if (reply->error() == QNetworkReply::NoError) {
			const auto doc = QJsonDocument::fromJson(reply->readAll());
			if (doc.isObject()) {
				auto data = ParseLyricsJsonObject(doc.object());
				if (data.found) {
					LyricsCache()[cacheKey] = data;
					callback(std::move(data));
					return;
				}
			}
		}
		SearchLyricsFallback(
			cacheKey,
			normArtist,
			normTitle,
			durationSeconds,
			std::move(callback));
	});
}

} // namespace Rabbit::Player
