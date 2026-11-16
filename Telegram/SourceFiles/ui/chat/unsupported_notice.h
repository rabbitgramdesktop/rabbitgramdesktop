/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#pragma once

#include "ui/text/text.h"

class Painter;

namespace Ui {

class RippleAnimation;
struct ChatPaintContext;

class UnsupportedNoticeCard final {
public:
	void setTexts(
		const QString &title,
		const QString &text,
		const QString &button);

	int resizeGetHeight(int availableWidth);

	void paint(
		Painter &p,
		const ChatPaintContext &context,
		QRect cardRect,
		RippleAnimation *ripple) const;
	void paintInBubble(
		Painter &p,
		const ChatPaintContext &context,
		QRect cardRect,
		RippleAnimation *ripple) const;

	void buttonPressedChanged(
		std::unique_ptr<RippleAnimation> &ripple,
		bool pressed,
		QPoint origin,
		Fn<void()> repaint) const;

	[[nodiscard]] int width() const;
	[[nodiscard]] int height() const;
	[[nodiscard]] QRect buttonRect() const;

private:
	struct Colors {
		QColor bg;
		QColor fg;
		QColor text;
	};

	void paintColored(
		Painter &p,
		const ChatPaintContext &context,
		QRect cardRect,
		RippleAnimation *ripple,
		const Colors &colors) const;

	Text::String _title;
	Text::String _text;
	Text::String _button;
	QSize _buttonSize;
	int _width = 0;
	int _height = 0;
	int _columnWidth = 0;
	int _textLines = 1;

};

} // namespace Ui
