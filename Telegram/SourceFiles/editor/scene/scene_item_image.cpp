/*
This file is part of rabbitGram Desktop,
the unofficial app based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/rabbitgramdesktop/rabbitgramdesktop/blob/dev/LEGAL
*/
#include "editor/scene/scene_item_image.h"

namespace Editor {

ItemImage::ItemImage(
	QPixmap &&pixmap,
	ItemBase::Data data)
: ItemBase(std::move(data))
, _pixmap(std::move(pixmap)) {
	if (flipped()) {
		performFlip();
	}
	setAspectRatio(_pixmap.isNull()
		? 1.0
		: (_pixmap.height() / float64(_pixmap.width())));
}

void ItemImage::paint(
		QPainter *p,
		const QStyleOptionGraphicsItem *option,
		QWidget *w) {
	p->setRenderHint(QPainter::SmoothPixmapTransform);
	p->drawPixmap(visibleRect().toRect(), _pixmap);
	ItemBase::paint(p, option, w);
}

QRectF ItemImage::visibleRect() const {
	return fittedRect(_pixmap.size() / style::DevicePixelRatio());
}

const QPixmap &ItemImage::pixmap() const {
	return _pixmap;
}

void ItemImage::performFlip() {
	_pixmap = _pixmap.transformed(QTransform().scale(-1, 1));
	update();
}

std::shared_ptr<ItemBase> ItemImage::duplicate(ItemBase::Data data) const {
	auto pixmap = _pixmap;
	return std::make_shared<ItemImage>(std::move(pixmap), std::move(data));
}

} // namespace Editor
