#pragma once

#include "lotusgram/lotusgram_settings.h"
#include <QtGui/QPainter>

namespace LotusGram {

// The caller paints either wallpaper or the normal opaque base first.
inline void PaintSurface(
		QPainter &p,
		QRect area,
		QColor base,
		QColor accent,
		bool overWallpaper = false) {
	const auto &config = Settings::instance();
	const auto glass = config.liquidGlassEnabled();
	if (!glass && !config.materialEnabled()) return;
	const auto radius = config.materialEnabled()
		? std::min(24., area.height() * .42) : 11.;
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	const auto card = QRectF(area).adjusted(4., 2., -4., -2.);
	base.setAlpha(overWallpaper && glass ? 201 : 255);
	p.setPen(Qt::NoPen);
	p.setBrush(base);
	p.drawRoundedRect(card, radius, radius);
	QLinearGradient tint(card.topLeft(), card.bottomRight());
	accent.setAlpha(glass ? 40 : 22);
	tint.setColorAt(0., accent);
	accent.setAlpha(5);
	tint.setColorAt(.74, accent);
	tint.setColorAt(1., QColor(255,255,255,glass ? 20 : 0));
	QLinearGradient edge(card.topLeft(), card.bottomRight());
	edge.setColorAt(0., QColor(255,255,255,glass ? 98 : 20));
	edge.setColorAt(.52, QColor(255,255,255,5));
	edge.setColorAt(1., QColor(255,255,255,glass ? 45 : 10));
	p.setPen(QPen(QBrush(edge), 1.));
	p.setBrush(tint);
	p.drawRoundedRect(card, radius, radius);
	p.restore();
}

} // namespace LotusGram
