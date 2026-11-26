/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#include "rabbit/ui/player/lyrics_widget.h"

#include "rabbit/lang/rabbit_lang.h"
#include "ui/painter.h"
#include "styles/style_widgets.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QTextOption>
#include <QtGui/QWheelEvent>

#include <algorithm>
#include <cmath>

namespace Rabbit::Player {
namespace {

constexpr auto kHorizontalPadding = 20;
constexpr auto kLinePaddingX = 12;
constexpr auto kLinePaddingY = 6;
constexpr auto kLineSpacing = 14;
constexpr auto kTopMaskHeight = 28;
constexpr auto kBottomMaskHeight = 42;
constexpr auto kManualScrollPauseMs = crl::time(3500);
constexpr auto kDefaultLastLineDurationMs = crl::time(4500);

[[nodiscard]] QFont LyricsFont() {
	auto font = st::semiboldFont->f;
	font.setPixelSize(23);
	font.setWeight(QFont::Bold);
	return font;
}

[[nodiscard]] QFont StatusFont() {
	auto font = st::normalFont->f;
	font.setPixelSize(15);
	font.setWeight(QFont::Medium);
	return font;
}

} // namespace

LyricsWidget::LyricsWidget(QWidget *parent)
: Ui::RpWidget(parent)
, _ticker([=](crl::time now) {
	if (!stepAnimations(now)) {
		_ticker.stop();
	}
	update();
}) {
	setMouseTracking(true);
}

void LyricsWidget::setLoading() {
	_loading = true;
	_found = false;
	_isSynced = false;
	_isInstrumental = false;
	_lines.clear();
	_activeIndex = -1;
	_hoveredIndex = -1;
	_scrollY = 0.0;
	_targetScrollY = 0.0;
	_contentHeight = 0;
	_contentAlpha = 0.0;
	ensureTickerRunning();
	update();
}

void LyricsWidget::setLyrics(const LyricsData &data) {
	_loading = false;
	_found = data.found;
	_isSynced = data.isSynced;
	_isInstrumental = data.isInstrumental;
	_source = data.source;
	_retryHovered = false;
	_retryRect = QRectF();
	_lines.clear();
	_activeIndex = -1;
	_hoveredIndex = -1;
	_manualScrollUntilMs = 0;
	_contentAlpha = 0.0;

	_lines.reserve(data.lines.size());
	for (const auto &line : data.lines) {
		VisualLine vl;
		vl.timeMs = line.timeMs;
		vl.text = line.text;
		vl.focus = 0.0;
		vl.hover = 0.0;
		_lines.push_back(std::move(vl));
	}

	relayout();
	_scrollY = 0.0;
	_targetScrollY = 0.0;
	updateActiveIndex(effectivePositionMs(), true);
	_scrollY = _targetScrollY;
	ensureTickerRunning();
	update();
}

void LyricsWidget::clear() {
	_loading = false;
	_found = false;
	_isSynced = false;
	_isInstrumental = false;
	_lines.clear();
	_activeIndex = -1;
	_hoveredIndex = -1;
	_scrollY = 0.0;
	_targetScrollY = 0.0;
	_contentHeight = 0;
	_ticker.stop();
	update();
}

void LyricsWidget::setPlaybackState(
		crl::time positionMs,
		crl::time durationMs,
		bool playing,
		float64 speed) {
	_syncPosMs = positionMs;
	_syncWallMs = crl::now();
	_durationMs = durationMs;
	_playing = playing;
	_playbackSpeed = (speed > 0.0) ? speed : 1.0;

	updateActiveIndex(positionMs);
	ensureTickerRunning();
	update();
}

void LyricsWidget::setTheme(const CoverTheme &theme) {
	_theme = theme;
	update();
}

void LyricsWidget::setSeekCallback(Fn<void(crl::time)> callback) {
	_seekCallback = std::move(callback);
}

void LyricsWidget::setRetryCallback(Fn<void()> callback) {
	_retryCallback = std::move(callback);
}

crl::time LyricsWidget::effectivePositionMs() const {
	if (!_playing) {
		return _syncPosMs;
	}
	const auto elapsed = std::max(crl::time(0), crl::now() - _syncWallMs);
	const auto pos = _syncPosMs + static_cast<crl::time>(elapsed * _playbackSpeed);
	return (_durationMs > 0) ? std::min(pos, _durationMs) : pos;
}

void LyricsWidget::ensureTickerRunning() {
	if (!isVisible()) {
		return;
	}
	if (!_ticker.animating()) {
		_lastTickMs = crl::now();
		_ticker.start();
	}
}

bool LyricsWidget::stepAnimations(crl::time now) {
	const auto dtMs = (_lastTickMs > 0)
		? std::clamp(now - _lastTickMs, crl::time(1), crl::time(50))
		: crl::time(16);
	_lastTickMs = now;
	const auto dt = dtMs / 1000.0;

	auto keepRunning = false;

	if (_loading) {
		_loadingPhase += dt * 4.2;
		keepRunning = true;
	}

	if (_contentAlpha < 1.0) {
		_contentAlpha = std::min(1.0, _contentAlpha + dt * 4.5);
		keepRunning = true;
	}

	if (_isSynced && _playing && !_lines.empty()) {
		updateActiveIndex(effectivePositionMs());
		keepRunning = true;
	}

	// Smooth exponential approach for Apple Music-like scroll & line focus.
	const auto scrollFactor = 1.0 - std::exp(-dt * 8.5);
	if (std::abs(_targetScrollY - _scrollY) > 0.35) {
		_scrollY += (_targetScrollY - _scrollY) * scrollFactor;
		keepRunning = true;
	} else {
		_scrollY = _targetScrollY;
	}

	const auto focusFactor = 1.0 - std::exp(-dt * 12.0);
	const auto hoverFactor = 1.0 - std::exp(-dt * 16.0);
	for (int i = 0; i < int(_lines.size()); ++i) {
		auto &line = _lines[i];
		const auto targetFocus = (i == _activeIndex) ? 1.0 : 0.0;
		if (std::abs(targetFocus - line.focus) > 0.004) {
			line.focus += (targetFocus - line.focus) * focusFactor;
			keepRunning = true;
		} else {
			line.focus = targetFocus;
		}

		const auto targetHover = (i == _hoveredIndex && _isSynced) ? 1.0 : 0.0;
		if (std::abs(targetHover - line.hover) > 0.004) {
			line.hover += (targetHover - line.hover) * hoverFactor;
			keepRunning = true;
		} else {
			line.hover = targetHover;
		}
	}

	return keepRunning;
}

void LyricsWidget::relayout() {
	const auto w = width();
	if (w <= 0) {
		return;
	}

	// Reserve ~6% width for the active line scale-up (1.06x) without clipping.
	const auto maxTextWidth = std::max(
		80.0,
		(w - 2 * kHorizontalPadding - 2 * kLinePaddingX) / 1.06);
	const auto font = LyricsFont();

	QTextOption opt;
	opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
	opt.setAlignment(Qt::AlignLeft);

	auto y = kTopMaskHeight + 12;
	for (auto &line : _lines) {
		line.layout = std::make_unique<QTextLayout>(line.text, font);
		line.layout->setTextOption(opt);
		line.layout->beginLayout();
		qreal localY = 0;
		while (true) {
			auto textLine = line.layout->createLine();
			if (!textLine.isValid()) {
				break;
			}
			textLine.setLineWidth(maxTextWidth);
			textLine.setPosition(QPointF(0, localY));
			localY += textLine.height() + 2;
		}
		line.layout->endLayout();

		line.top = y;
		line.height = int(std::ceil(localY)) + 2 * kLinePaddingY;
		y += line.height + kLineSpacing;
	}
	_contentHeight = y + (_source.isEmpty() ? 0 : 28) + kBottomMaskHeight + std::max(0, height() / 2);

	if (_activeIndex >= 0 && _activeIndex < int(_lines.size())) {
		updateActiveIndex(effectivePositionMs(), true);
	}
}

void LyricsWidget::updateActiveIndex(crl::time positionMs, bool forceScroll) {
	if (!_isSynced || _lines.empty()) {
		return;
	}

	int newIndex = -1;
	for (int i = 0; i < int(_lines.size()); ++i) {
		if (_lines[i].timeMs <= positionMs + 80) {
			newIndex = i;
		} else {
			break;
		}
	}

	const auto changed = (newIndex != _activeIndex);
	_activeIndex = newIndex;

	if ((changed || forceScroll) && height() > 0) {
		const auto now = crl::now();
		if (forceScroll || now >= _manualScrollUntilMs) {
			const auto maxScroll = std::max(0.0, float64(_contentHeight - height()));
			if (_activeIndex >= 0 && _activeIndex < int(_lines.size())) {
				const auto &active = _lines[_activeIndex];
				const auto anchorY = height() * 0.28;
				const auto desired = float64(active.top) - anchorY;
				_targetScrollY = std::clamp(desired, 0.0, maxScroll);
			} else {
				_targetScrollY = 0.0;
			}
		}
	}
}

int LyricsWidget::lineAtPoint(const QPoint &pos) const {
	if (_lines.empty() || !rect().contains(pos)) {
		return -1;
	}
	const auto docY = pos.y() + _scrollY;
	for (int i = 0; i < int(_lines.size()); ++i) {
		const auto &line = _lines[i];
		if (docY >= line.top && docY <= line.top + line.height) {
			return i;
		}
	}
	return -1;
}

QColor LyricsWidget::baseTextColor() const {
	return _theme.valid ? _theme.text : st::windowFg->c;
}

QColor LyricsWidget::secondaryTextColor() const {
	return _theme.valid ? _theme.textSecondary : st::windowSubTextFg->c;
}

QColor LyricsWidget::hoverBgColor() const {
	return _theme.valid ? _theme.buttonBg : st::windowBgOver->c;
}

void LyricsWidget::resizeEvent(QResizeEvent *e) {
	Ui::RpWidget::resizeEvent(e);
	relayout();
}

void LyricsWidget::showEvent(QShowEvent *e) {
	Ui::RpWidget::showEvent(e);
	ensureTickerRunning();
}

void LyricsWidget::hideEvent(QHideEvent *e) {
	Ui::RpWidget::hideEvent(e);
	_ticker.stop();
}

void LyricsWidget::mouseMoveEvent(QMouseEvent *e) {
	if (!_loading && !_found && !_retryRect.isEmpty()) {
		const auto overRetry = _retryRect.contains(e->position());
		if (overRetry != _retryHovered) {
			_retryHovered = overRetry;
			setCursor(overRetry ? style::cur_pointer : style::cur_default);
			update();
		}
		return;
	}
	const auto idx = _isSynced ? lineAtPoint(e->pos()) : -1;
	if (idx != _hoveredIndex) {
		_hoveredIndex = idx;
		setCursor((_hoveredIndex >= 0) ? style::cur_pointer : style::cur_default);
		ensureTickerRunning();
		update();
	}
}

void LyricsWidget::mousePressEvent(QMouseEvent *e) {
	if (e->button() == Qt::LeftButton) {
		if (!_loading && !_found && _retryRect.contains(e->position()) && _retryCallback) {
			_retryCallback();
			return;
		}
		if (_isSynced) {
			const auto idx = lineAtPoint(e->pos());
			if (idx >= 0 && idx < int(_lines.size()) && _seekCallback) {
				_manualScrollUntilMs = 0;
				_seekCallback(_lines[idx].timeMs);
				return;
			}
		}
	}
	Ui::RpWidget::mousePressEvent(e);
}

void LyricsWidget::leaveEventHook(QEvent *e) {
	if (_hoveredIndex != -1 || _retryHovered) {
		_hoveredIndex = -1;
		_retryHovered = false;
		setCursor(style::cur_default);
		ensureTickerRunning();
		update();
	}
	Ui::RpWidget::leaveEventHook(e);
}

void LyricsWidget::wheelEvent(QWheelEvent *e) {
	if (_lines.empty() || _contentHeight <= height()) {
		e->ignore();
		return;
	}
	const auto delta = e->angleDelta().y();
	if (delta == 0) {
		return;
	}
	const auto maxScroll = std::max(0.0, float64(_contentHeight - height()));
	_targetScrollY = std::clamp(_targetScrollY - delta * 0.65, 0.0, maxScroll);
	_manualScrollUntilMs = crl::now() + kManualScrollPauseMs;
	ensureTickerRunning();
	update();
	e->accept();
}

void LyricsWidget::paintEvent(QPaintEvent *e) {
	if (width() <= 0 || height() <= 0) {
		return;
	}

	const auto dpr = style::DevicePixelRatio();
	const auto pixelSize = size() * dpr;
	if (_maskBuffer.size() != pixelSize) {
		_maskBuffer = QImage(pixelSize, QImage::Format_ARGB32_Premultiplied);
		_maskBuffer.setDevicePixelRatio(dpr);
	}
	_maskBuffer.fill(Qt::transparent);

	{
		QPainter p(&_maskBuffer);
		p.setRenderHint(QPainter::Antialiasing);
		p.setRenderHint(QPainter::TextAntialiasing);
		p.setOpacity(_contentAlpha);

		const auto textCol = baseTextColor();
		const auto subCol = secondaryTextColor();

		if (_loading) {
			// Pulsing 3-dot loader.
			const auto cx = width() / 2.0;
			const auto cy = height() / 2.0 - 12.0;
			p.setPen(Qt::NoPen);
			for (int i = 0; i < 3; ++i) {
				const auto wave = 0.5 + 0.5 * std::sin(_loadingPhase - i * 0.9);
				auto dotCol = textCol;
				dotCol.setAlphaF(0.25 + 0.65 * wave);
				p.setBrush(dotCol);
				const auto r = 4.0 + 1.5 * wave;
				p.drawEllipse(QPointF(cx + (i - 1) * 18.0, cy), r, r);
			}
			p.setFont(StatusFont());
			p.setPen(subCol);
			p.drawText(
				QRectF(24, cy + 16, width() - 48, 28),
				Qt::AlignHCenter | Qt::AlignTop,
				ktr(u"rtg_player_lyrics_loading"_q));
		} else if (!_found || _isInstrumental || _lines.empty()) {
			p.setFont(StatusFont());
			p.setPen(subCol);
			const auto msg = _isInstrumental
				? ktr(u"rtg_player_lyrics_instrumental"_q)
				: ktr(u"rtg_player_lyrics_not_found"_q);
			const auto textY = _found ? 0 : -20;
			p.drawText(
				rect().adjusted(24, textY, -24, textY),
				Qt::AlignCenter | Qt::TextWordWrap,
				msg);
			if (!_found && _retryCallback) {
				const auto btnW = 124.0;
				const auto btnH = 34.0;
				_retryRect = QRectF(
					(width() - btnW) / 2.0,
					height() / 2.0 + 14.0,
					btnW,
					btnH);
				auto bg = hoverBgColor();
				if (_retryHovered) {
					bg.setAlphaF(std::min(1.0, bg.alphaF() + 0.14));
				}
				p.setPen(Qt::NoPen);
				p.setBrush(bg);
				p.drawRoundedRect(_retryRect, btnH / 2.0, btnH / 2.0);
				auto btnFont = st::semiboldFont->f;
				btnFont.setPixelSize(13);
				p.setFont(btnFont);
				p.setPen(textCol);
				p.drawText(_retryRect, Qt::AlignCenter, ktr(u"rtg_player_lyrics_retry"_q));
			} else {
				_retryRect = QRectF();
			}
		} else {
			_retryRect = QRectF();
			const auto posMs = effectivePositionMs();
			const auto viewTop = _scrollY;
			const auto viewBottom = _scrollY + height();

			for (int i = 0; i < int(_lines.size()); ++i) {
				const auto &line = _lines[i];
				if (!line.layout) {
					continue;
				}
				const auto y = float64(line.top) - viewTop;
				if (line.top + line.height < viewTop - 40 || line.top > viewBottom + 40) {
					continue;
				}

				const auto x = float64(kHorizontalPadding);
				const auto boxW = float64(width() - 2 * kHorizontalPadding);

				if (line.hover > 0.01) {
					auto bg = hoverBgColor();
					bg.setAlphaF(bg.alphaF() * line.hover * 0.85);
					p.setPen(Qt::NoPen);
					p.setBrush(bg);
					p.drawRoundedRect(
						QRectF(x, y, boxW, line.height),
						12.0,
						12.0);
				}

				// Active line scales gently from 1.0 to 1.055 around its left-center.
				const auto scale = 1.0 + 0.055 * line.focus;
				const auto textOriginX = x + kLinePaddingX;
				const auto textOriginY = y + kLinePaddingY;

				p.save();
				p.translate(textOriginX, textOriginY + line.height * 0.5 - kLinePaddingY);
				p.scale(scale, scale);
				p.translate(0, -(line.height * 0.5 - kLinePaddingY));

				if (!_isSynced) {
					auto c = textCol;
					c.setAlphaF(0.88);
					p.setPen(c);
					line.layout->draw(&p, QPointF(0, 0));
				} else if (i == _activeIndex) {
					// Compute karaoke sweep progress [0..1] across this line's duration.
					const auto startMs = line.timeMs;
					const auto endMs = (i + 1 < int(_lines.size()))
						? _lines[i + 1].timeMs
						: ((_durationMs > startMs) ? _durationMs : (startMs + kDefaultLastLineDurationMs));
					const auto spanMs = std::max(crl::time(250), endMs - startMs);
					const auto progress = std::clamp(
						float64(posMs - startMs) / float64(spanMs),
						0.0,
						1.0);

					// Distribute sweep across wrapped sub-lines proportional to their natural text width.
					const auto subCount = line.layout->lineCount();
					qreal totalSubWidth = 0;
					for (int s = 0; s < subCount; ++s) {
						totalSubWidth += std::max(1.0, line.layout->lineAt(s).naturalTextWidth());
					}
					const auto targetLitWidth = totalSubWidth * progress;
					qreal accumulatedWidth = 0;

					auto dimCol = textCol;
					dimCol.setAlphaF(0.36 + 0.14 * (1.0 - line.focus));
					auto litCol = textCol;
					litCol.setAlphaF(1.0);

					for (int s = 0; s < subCount; ++s) {
						const auto subLine = line.layout->lineAt(s);
						const auto subW = std::max(1.0, subLine.naturalTextWidth());
						const auto subProg = std::clamp(
							(targetLitWidth - accumulatedWidth) / subW,
							0.0,
							1.0);
						accumulatedWidth += subW;

						if (subProg <= 0.001) {
							p.setPen(dimCol);
							subLine.draw(&p, QPointF(0, 0));
						} else if (subProg >= 0.999) {
							p.setPen(litCol);
							subLine.draw(&p, QPointF(0, 0));
						} else {
							const auto lineX = subLine.position().x();
							const auto feather = std::min(22.0, subW * 0.25);
							const auto gradStart = lineX;
							const auto gradEnd = lineX + subW;
							const auto sweepCenter = lineX + subW * subProg;

							QLinearGradient grad(gradStart, 0, gradEnd, 0);
							const auto s0 = std::clamp((sweepCenter - feather - gradStart) / subW, 0.0, 1.0);
							const auto s1 = std::clamp((sweepCenter + feather - gradStart) / subW, 0.0, 1.0);
							grad.setColorAt(0.0, litCol);
							if (s0 > 0.0) {
								grad.setColorAt(s0, litCol);
							}
							if (s1 > s0 && s1 < 1.0) {
								grad.setColorAt(s1, dimCol);
							}
							grad.setColorAt(1.0, dimCol);
							p.setPen(QPen(QBrush(grad), 1.0));
							subLine.draw(&p, QPointF(0, 0));
						}
					}
				} else {
					const auto past = (_activeIndex >= 0 && i < _activeIndex);
					const auto restAlpha = past ? 0.35 : 0.48;
					const auto alpha = restAlpha + (1.0 - restAlpha) * line.focus;
					auto c = textCol;
					c.setAlphaF(alpha);
					p.setPen(c);
					line.layout->draw(&p, QPointF(0, 0));
				}

				p.restore();
			}

			if (!_source.isEmpty() && !_lines.empty()) {
				const auto &last = _lines.back();
				const auto sourceY = float64(last.top + last.height + 6) - viewTop;
				if (sourceY < height() + 40) {
					auto sourceFont = st::normalFont->f;
					sourceFont.setPixelSize(12);
					p.setFont(sourceFont);
					auto sourceCol = subCol;
					sourceCol.setAlphaF(0.6);
					p.setPen(sourceCol);
					p.drawText(
						QRectF(kHorizontalPadding + kLinePaddingX, sourceY, width() - 2 * kHorizontalPadding, 20),
						Qt::AlignLeft | Qt::AlignVCenter,
						ktr(u"rtg_player_lyrics_source"_q, { u"source"_q, _source }));
				}
			}
		}

		// Soft top & bottom fade-out mask.
		if (!_loading && _found && !_isInstrumental && !_lines.empty()) {
			p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
			QLinearGradient maskGrad(0, 0, 0, height());
			const auto topStop = std::clamp(float64(kTopMaskHeight) / height(), 0.0, 0.4);
			const auto botStop = std::clamp(1.0 - float64(kBottomMaskHeight) / height(), 0.6, 1.0);
			maskGrad.setColorAt(0.0, QColor(0, 0, 0, 0));
			maskGrad.setColorAt(topStop, QColor(0, 0, 0, 255));
			maskGrad.setColorAt(botStop, QColor(0, 0, 0, 255));
			maskGrad.setColorAt(1.0, QColor(0, 0, 0, 0));
			p.fillRect(rect(), maskGrad);
		}
	}

	QPainter out(this);
	out.drawImage(0, 0, _maskBuffer);
}

} // namespace Rabbit::Player
