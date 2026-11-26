/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#pragma once

#include "rabbit/ui/player/cover_theme.h"
#include "rabbit/ui/player/lyrics_provider.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"

#include <QtGui/QImage>
#include <QtGui/QTextLayout>
#include <memory>
#include <vector>

namespace Rabbit::Player {

class LyricsWidget final : public Ui::RpWidget {
public:
	explicit LyricsWidget(QWidget *parent);

	void setLoading();
	void setLyrics(const LyricsData &data);
	void clear();

	void setPlaybackState(
		crl::time positionMs,
		crl::time durationMs,
		bool playing,
		float64 speed = 1.0);
	void setTheme(const CoverTheme &theme);

	void setSeekCallback(Fn<void(crl::time)> callback);
	void setRetryCallback(Fn<void()> callback);

protected:
	void paintEvent(QPaintEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void leaveEventHook(QEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;
	void showEvent(QShowEvent *e) override;
	void hideEvent(QHideEvent *e) override;

private:
	struct VisualLine {
		crl::time timeMs = 0;
		QString text;
		std::unique_ptr<QTextLayout> layout;
		int top = 0;
		int height = 0;
		float64 focus = 0.0;
		float64 hover = 0.0;
	};

	void relayout();
	void updateActiveIndex(crl::time positionMs, bool forceScroll = false);
	[[nodiscard]] crl::time effectivePositionMs() const;
	void ensureTickerRunning();
	bool stepAnimations(crl::time now);
	[[nodiscard]] int lineAtPoint(const QPoint &pos) const;
	[[nodiscard]] QColor baseTextColor() const;
	[[nodiscard]] QColor secondaryTextColor() const;
	[[nodiscard]] QColor hoverBgColor() const;

	std::vector<VisualLine> _lines;
	bool _loading = false;
	bool _isSynced = false;
	bool _isInstrumental = false;
	bool _found = false;
	bool _retryHovered = false;
	QString _source;
	mutable QRectF _retryRect;

	int _contentHeight = 0;
	int _activeIndex = -1;
	int _hoveredIndex = -1;

	float64 _scrollY = 0.0;
	float64 _targetScrollY = 0.0;
	crl::time _manualScrollUntilMs = 0;

	crl::time _syncPosMs = 0;
	crl::time _syncWallMs = 0;
	crl::time _durationMs = 0;
	bool _playing = false;
	float64 _playbackSpeed = 1.0;

	float64 _contentAlpha = 0.0;
	float64 _loadingPhase = 0.0;
	crl::time _lastTickMs = 0;

	CoverTheme _theme;
	Ui::Animations::Basic _ticker;
	QImage _maskBuffer;

	Fn<void(crl::time)> _seekCallback;
	Fn<void()> _retryCallback;
};

} // namespace Rabbit::Player
