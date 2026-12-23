#include "slides/slide-preview.hpp"

#include "slides/slide-render.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

namespace laycue::slides {

QImage previewStage(const QSize &size)
{
	QImage image(size, QImage::Format_ARGB32_Premultiplied);
	if (image.isNull())
		return image;
	const double W = size.width(), H = size.height();
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	QLinearGradient wall(0, 0, 0, H);
	wall.setColorAt(0.0, QColor(0x3A, 0x46, 0x5E));
	wall.setColorAt(1.0, QColor(0x17, 0x1B, 0x26));
	p.fillRect(image.rect(), wall);
	for (const double x : {0.22, 0.52, 0.80}) {
		QRadialGradient lamp(QPointF(W * x, -H * 0.1), H * 0.9);
		lamp.setColorAt(0.0, QColor(0xC8, 0xD8, 0xFF, 70));
		lamp.setColorAt(1.0, QColor(0xC8, 0xD8, 0xFF, 0));
		p.setBrush(lamp);
		p.drawRect(image.rect());
	}
	// Head and shoulders, a little right of the middle so looks with words on the left can be judged too.
	const QPointF at(W * 0.60, H * 0.30);
	const double r = H * 0.115;
	QPainterPath body;
	body.moveTo(at.x() - r * 2.5, H);
	body.cubicTo(at.x() - r * 2.4, at.y() + r * 1.9, at.x() - r * 1.0, at.y() + r * 1.6, at.x(), at.y() + r * 1.5);
	body.cubicTo(at.x() + r * 1.0, at.y() + r * 1.6, at.x() + r * 2.4, at.y() + r * 1.9, at.x() + r * 2.5, H);
	body.closeSubpath();
	p.setBrush(QColor(0x5A, 0x4A, 0x44));
	p.drawPath(body);
	p.setBrush(QColor(0x8A, 0x62, 0x4C));
	p.drawRect(QRectF(at.x() - r * 0.38, at.y() + r * 0.6, r * 0.76, r * 1.2));
	p.drawEllipse(at, r * 0.82, r);
	return image;
}

QImage previewSlide(const SlideStyle &style, const QString &text, const QString &caption, const QSize &size)
{
	// Drawn at a workable size, then made small: letters stay clean and nothing falls below its smallest size.
	const int W = 960, H = W * 9 / 16;
	QImage image = previewStage(QSize(W, H));
	SlideRequest r;
	r.text = text;
	r.caption = caption;
	r.style = style;
	if (style.fill == int(Fill::Picture) && !style.picture.empty())
		r.picture = QImage(QString::fromStdString(style.picture));
	r.canvasWidth = W;
	r.canvasHeight = H;
	{
		QPainter p(&image);
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		const QRect back = backdropRect(style, W, H);
		if (!back.isEmpty())
			p.drawImage(back, renderBackdrop(style, 2.0, W, H, 0.25, 1.0));
		p.drawImage(0, 0, renderSlide(r));
		const QRect decor = decorRect(style, W, H);
		if (!decor.isEmpty())
			p.drawImage(decor, renderDecor(style, 1.0, decor.size(), 1.0));
	}
	return image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

} // namespace laycue::slides
