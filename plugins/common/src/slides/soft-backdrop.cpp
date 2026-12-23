#include "slides/soft-backdrop.hpp"

#include "slides/slide-render.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QString>

#include <algorithm>

namespace laycue::slides {

namespace {

constexpr int kSmall = 48;    // how wide the picture gets before it is stretched again: this is the blur
constexpr int kDarken = 60;   // of 255
constexpr double kDrift = 11; // seconds into the moving colours: a moment where all three show

QColor rgb(uint32_t c)
{
	return QColor::fromRgb(int(c >> 16) & 255, int(c >> 8) & 255, int(c) & 255);
}

// Each point becomes the average of its neighbours, a few times over: smooth, with no visible squares.
QImage smoothed(QImage image)
{
	for (int pass = 0; pass < 3; ++pass) {
		const QImage from = image;
		for (int y = 0; y < image.height(); ++y) {
			for (int x = 0; x < image.width(); ++x) {
				int r = 0, g = 0, b = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						const QRgb c = from.pixel(std::clamp(x + dx, 0, from.width() - 1),
									  std::clamp(y + dy, 0, from.height() - 1));
						r += qRed(c);
						g += qGreen(c);
						b += qBlue(c);
					}
				}
				image.setPixel(x, y, qRgb(r / 9, g / 9, b / 9));
			}
		}
	}
	return image;
}

} // namespace

QImage softPicture(const QImage &picture, const QSize &canvas)
{
	if (picture.isNull() || canvas.width() < 16 || canvas.height() < 16)
		return QImage();
	const QSize small(kSmall, std::max(4, kSmall * canvas.height() / canvas.width()));
	// In steps, so every part of a big picture counts.
	QImage step = picture.scaled(small * 4, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	step = step.copy((step.width() - small.width() * 4) / 2, (step.height() - small.height() * 4) / 2,
			 small.width() * 4, small.height() * 4);
	QImage flat(step.size(), QImage::Format_RGB32); // a see-through picture gets black behind it
	flat.fill(Qt::black);
	{
		QPainter p(&flat);
		p.drawImage(0, 0, step);
	}
	QImage soft = smoothed(flat.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
	for (int width = kSmall * 4; width < canvas.width(); width *= 4)
		soft = soft.scaled(width, std::max(4, width * canvas.height() / canvas.width()), Qt::IgnoreAspectRatio,
				   Qt::SmoothTransformation);
	soft = soft.scaled(canvas, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
		       .convertToFormat(QImage::Format_RGB32);
	QPainter p(&soft);
	p.fillRect(soft.rect(), QColor(0, 0, 0, kDarken));
	return soft;
}

QImage softBackdrop(const SlideStyle &look, const QSize &canvas)
{
	SlideStyle s = look;
	sanitize(s);
	if (s.fill == int(Fill::Picture) && !s.picture.empty()) {
		const QImage picture(QString::fromStdString(s.picture));
		if (!picture.isNull())
			return softPicture(picture, canvas);
	}
	QImage colours;
	if (s.fill == int(Fill::Moving)) {
		s.layout = int(Layout::FullScreen);
		colours = renderBackdrop(s, kDrift, canvas.width(), canvas.height(), 0.25, 1.0);
	}
	if (colours.isNull()) {
		colours = QImage(384, 216, QImage::Format_RGB32);
		const QPointF end = s.direction == int(Direction::Down)     ? QPointF(0, 216)
				    : s.direction == int(Direction::Across) ? QPointF(384, 0)
									    : QPointF(384, 216);
		QLinearGradient g(QPointF(0, 0), end);
		g.setColorAt(0, rgb(s.color1));
		g.setColorAt(1, rgb(s.fill == int(Fill::Solid) ? s.color1 : s.color2));
		QPainter p(&colours);
		p.fillRect(colours.rect(), g);
	}
	return softPicture(colours, canvas);
}

} // namespace laycue::slides
