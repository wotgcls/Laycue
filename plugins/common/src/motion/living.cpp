#include "motion/living.hpp"

#include "motion/blinds.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace laycue::motion {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMostPixels = 160000; // the layer is made smaller than the bar until it fits in this
constexpr double kCrossEvery = 14.0;   // seconds between two lights over the bar
constexpr double kCrossTakes = 4.5;

// 1 when the two colours are the same, 0 when they are clearly different.
double alike(QRgb a, QRgb b)
{
	const double r = qRed(a) - qRed(b), g = qGreen(a) - qGreen(b), bl = qBlue(a) - qBlue(b);
	return std::clamp(1.0 - (std::sqrt(r * r + g * g + bl * bl) - 40.0) / 70.0, 0.0, 1.0);
}

// The same number every time for the same i and k, spread evenly over 0..1.
double steady(int i, int k)
{
	const double v = std::sin(i * 127.1 + k * 311.7) * 43758.5453;
	return v - std::floor(v);
}

QColor withAlpha(QColor c, double alpha)
{
	c.setAlphaF(float(std::clamp(alpha, 0.0, 1.0)));
	return c;
}

// How bright a colour looks, 0..1.
double brightness(QRgb c)
{
	return (0.2126 * std::pow(qRed(c), 2.2) + 0.7152 * std::pow(qGreen(c), 2.2) +
		0.0722 * std::pow(qBlue(c), 2.2)) /
	       std::pow(255.0, 2.2);
}

// How much of the mask there is around each point.
QImage around(const QImage &mask, double reach)
{
	const QSize few(std::max(1, int(mask.width() / reach)), std::max(1, int(mask.height() / reach)));
	return mask.scaled(few, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
		.scaled(mask.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
		.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

void cutTo(QPainter &p, const QImage &mask)
{
	p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
	p.drawImage(0, 0, mask);
	p.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

// A soft slanted band of light with its middle at `x`.
void band(QPainter &p, const QSize &size, double x, double half, double strength)
{
	const double lean = size.height() * 0.45;
	QLinearGradient g(QPointF(x - half, 0), QPointF(x + half, lean * half / std::max(1.0, half + lean)));
	g.setColorAt(0.0, withAlpha(Qt::white, 0));
	g.setColorAt(0.5, withAlpha(Qt::white, strength));
	g.setColorAt(1.0, withAlpha(Qt::white, 0));
	p.fillRect(QRect(QPoint(0, 0), size), g);
}

// How much the design leans: how far its ends move to the right per pixel down. 0 for an upright or a rounded one.
double leanOf(const QImage &shape)
{
	const int h = shape.height(), w = shape.width();
	const auto ends = [&](double at, int &from, int &to) {
		const auto *line =
			reinterpret_cast<const QRgb *>(shape.constScanLine(std::clamp(int(h * at), 0, h - 1)));
		from = w;
		to = -1;
		for (int x = 0; x < w; ++x) {
			if (qAlpha(line[x]) > 90) {
				from = std::min(from, x);
				to = x;
			}
		}
		return to > from;
	};
	int l1, r1, l2, r2, l3, r3;
	if (h < 12 || !ends(0.2, l1, r1) || !ends(0.5, l2, r2) || !ends(0.8, l3, r3))
		return 0.0;
	const auto slope = [&](int a, int b, int c) {
		const double s = (c - a) / (0.6 * h);
		const bool straight = std::fabs(b - (a + c) / 2.0) <= 1.5; // a tab or a step is not a slant
		return straight && std::fabs(s) > 0.08 && std::fabs(s) < 0.8 ? s : 0.0;
	};
	const double left = slope(l1, l2, l3), right = slope(r1, r2, r3);
	// Only when both ends lean the same way: one cut or curved end does not make the bar lean.
	return left * right > 0.0 ? (left + right) / 2.0 : 0.0;
}

} // namespace

void Living::prepare(const QImage &still, Life life, const QColor &accent, const QColor &words, double ribs)
{
	clear();
	if (life == Life::Auto || life == Life::Off || still.width() < 32 || still.height() < 16)
		return;
	const QImage image = still.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	// The part of the picture that has something in it (a soft shadow does not count).
	int left = image.width(), right = -1, top = image.height(), bottom = -1;
	for (int y = 0; y < image.height(); y += 2) {
		const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
		for (int x = 0; x < image.width(); x += 2) {
			if (qAlpha(line[x]) > 90) {
				left = std::min(left, x);
				right = std::max(right, x);
				top = std::min(top, y);
				bottom = y;
			}
		}
	}
	if (right - left < 16 || bottom - top < 1)
		return;
	const QRect box = QRect(QPoint(left - 2, top - 2), QPoint(right + 3, bottom + 3)).intersected(image.rect());
	const double small = std::min(0.5, std::sqrt(kMostPixels / (double(box.width()) * box.height())));
	const QSize size(std::max(8, int(box.width() * small)), std::max(4, int(box.height() * small)));
	const QImage part = image.copy(box)
				    .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
				    .convertToFormat(QImage::Format_ARGB32);

	QImage shape(size, QImage::Format_ARGB32_Premultiplied);
	QImage accents(size, QImage::Format_ARGB32_Premultiplied);
	const bool separate = alike(accent.rgb(), words.rgb()) < 0.5; // else the light would run over the words
	double accentAmount = 0.0;
	for (int y = 0; y < size.height(); ++y) {
		const auto *from = reinterpret_cast<const QRgb *>(part.constScanLine(y));
		auto *to = reinterpret_cast<QRgb *>(shape.scanLine(y));
		auto *run = reinterpret_cast<QRgb *>(accents.scanLine(y));
		for (int x = 0; x < size.width(); ++x) {
			const double a = qAlpha(from[x]);
			to[x] = qRgba(0, 0, 0, int(a * (1.0 - alike(from[x], words.rgb()))));
			const double on = separate ? a * alike(from[x], accent.rgb()) : 0.0;
			run[x] = qRgba(0, 0, 0, int(on));
			accentAmount += on;
		}
	}
	const double unit = size.width() / double(box.width()) * image.width() / 1920.0;
	// Light words on a bright bar would drown in more light: there it is held back. A thin line of the accent colour
	// may shine, a whole tab (which can hold words of its own) only a little.
	QImage wordMask(size, QImage::Format_ARGB32_Premultiplied);
	for (int y = 0; y < size.height(); ++y) {
		const auto *from = reinterpret_cast<const QRgb *>(part.constScanLine(y));
		auto *to = reinterpret_cast<QRgb *>(wordMask.scanLine(y));
		for (int x = 0; x < size.width(); ++x)
			to[x] = qRgba(0, 0, 0, int(qAlpha(from[x]) * alike(from[x], words.rgb())));
	}
	const bool lightWords = brightness(words.rgb()) > 0.35;
	const QImage nearWords = around(wordMask, std::max(2.0, 48.0 * unit));
	const QImage thick = around(accents, std::max(2.0, 20.0 * unit));
	for (int y = 0; y < size.height(); ++y) {
		const auto *from = reinterpret_cast<const QRgb *>(part.constScanLine(y));
		const auto *words1 = reinterpret_cast<const QRgb *>(nearWords.constScanLine(y));
		const auto *thick1 = reinterpret_cast<const QRgb *>(thick.constScanLine(y));
		auto *to = reinterpret_cast<QRgb *>(shape.scanLine(y));
		auto *run = reinterpret_cast<QRgb *>(accents.scanLine(y));
		for (int x = 0; x < size.width(); ++x) {
			double keep = 1.0;
			if (lightWords) {
				const double close = std::min(1.0, qAlpha(words1[x]) / 255.0 * 6.0);
				keep = 1.0 - close * std::min(0.75, brightness(from[x]) * 2.6);
			}
			// Quieter behind the words, and no slats on the soft shadow around the bar.
			keep *= 1.0 - 0.5 * std::min(1.0, qAlpha(words1[x]) / 255.0 * 4.0);
			if (life == Life::Blinds)
				keep *= std::clamp((qAlpha(from[x]) - 50) / 60.0, 0.0, 1.0);
			to[x] = qRgba(0, 0, 0, int(qAlpha(to[x]) * keep));
			run[x] = qRgba(0, 0, 0, int(qAlpha(run[x]) * keep * (1.0 - 0.6 * qAlpha(thick1[x]) / 255.0)));
		}
	}
	const double small1 = size.width() / double(box.width());
	const double tall = size.height();
	slat_ = std::max(4.0, ribs > 0.0 ? ribs * small1 : std::clamp(tall * 0.2, 18.0 * unit, 38.0 * unit));
	first_ = (left - box.left()) * small1;
	lean_ = life == Life::Blinds ? leanOf(part) : 0.0;
	life_ = life;
	accent_ = accent;
	box_ = box;
	unit_ = unit;
	shape_ = shape;
	if (accentAmount > 255.0 * 12)
		accents_ = accents;
}

// Every row is the same row, moved a little when the slats lean: it is worked out once and copied.
QImage Living::blinds(double seconds) const
{
	const int w = shape_.width(), h = shape_.height();
	const int side = int(std::ceil(std::fabs(lean_) * h)) + 1;
	std::vector<QRgb> row(size_t(w + 2 * side));
	const double time = blindsTime(seconds, kBlindsEvery, kBlindsTake);
	double fold = 0.0;
	double lastSlat = -1e9;
	for (size_t i = 0; i < row.size(); ++i) {
		const double at = (double(i) - side + 0.5 - first_) / slat_, slat = std::floor(at);
		if (slat != lastSlat) {
			fold = foldAt(time, std::clamp((slat + 0.5) * slat_ / w, 0.0, 1.0));
			lastSlat = slat;
		}
		const double light = slatLight(fold, at - slat), shade = slatShade(fold, at - slat);
		const int white = int(std::lround(255.0 * light * (1.0 - shade)));
		row[i] = qRgba(white, white, white, int(std::lround(255.0 * (1.0 - (1.0 - light) * (1.0 - shade)))));
	}
	QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
	for (int y = 0; y < h; ++y) {
		const int moved = std::clamp(side - int(std::lround(lean_ * (y - h / 2.0))), 0, 2 * side);
		std::memcpy(image.scanLine(y), row.data() + moved, size_t(w) * sizeof(QRgb));
	}
	return image;
}

QImage Living::frame(double seconds, double opacity) const
{
	if (empty() || opacity <= 0.0)
		return QImage();
	const QSize size = shape_.size();
	const double w = size.width(), h = size.height();
	QImage image(size, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	const QColor bright =
		QColor::fromRgb((accent_.red() + 255) / 2, (accent_.green() + 255) / 2, (accent_.blue() + 255) / 2);
	switch (life_) {
	case Life::Blinds:
		p.drawImage(0, 0, blinds(seconds));
		break;
	case Life::Glow: {
		const QColor colours[3] = {withAlpha(accent_, 0.24), withAlpha(bright, 0.15), withAlpha(accent_, 0.20)};
		const double reach = std::clamp(w * 0.24, h * 0.8, h * 3.0);
		for (int i = 0; i < 3; ++i) {
			const QPointF at(w * (0.5 + 0.48 * std::sin(seconds * (0.31 + 0.07 * i) + i * 2.2)),
					 h * (0.5 + 0.4 * std::sin(seconds * (0.43 - 0.06 * i) + i)));
			QRadialGradient g(at, reach * (1.0 + 0.15 * std::sin(seconds * 0.8 + i * 1.7)));
			g.setColorAt(0.0, colours[i]);
			g.setColorAt(1.0, withAlpha(colours[i], 0));
			p.fillRect(image.rect(), g);
		}
		break;
	}
	case Life::Sparkle: {
		const double u = unit_;
		const int count = std::clamp(int(w * h / (3400 * u * u)), 12, 70);
		for (int i = 0; i < count; ++i) {
			const double takes = 2.6 + steady(i, 1) * 3.0;
			const double turn = seconds / takes + steady(i, 2);
			const double at = turn - std::floor(turn);
			const int round = int(std::floor(turn)); // somewhere else each time
			const QPointF c(steady(i + round * 97, 3) * w, steady(i + round * 97, 4) * h - at * 16.0 * u);
			const double light = std::pow(std::sin(at * kPi), 2.0);
			const double r = (2.4 + steady(i, 5) * 3.6) * u;
			QRadialGradient g(c, r * 2.2);
			g.setColorAt(0.0, withAlpha(bright, light * 0.95));
			g.setColorAt(0.35, withAlpha(bright, light * 0.4));
			g.setColorAt(1.0, withAlpha(bright, 0));
			p.setBrush(g);
			p.drawEllipse(c, r * 2.2, r * 2.2);
			if (i % 3 == 0) { // some of them catch the light as a small star
				p.setBrush(withAlpha(Qt::white, light * 0.85));
				p.drawEllipse(c, r * 2.6 * light, 0.7 * u);
				p.drawEllipse(c, 0.7 * u, r * 2.6 * light);
			}
		}
		break;
	}
	case Life::Snow: {
		const double u = unit_;
		const int count = std::clamp(int(w * h / (3000 * u * u)), 14, 90);
		for (int i = 0; i < count; ++i) {
			const double near = steady(i, 1); // near flakes are bigger and fall faster
			const double r = (1.8 + near * 4.2) * u;
			const double fall = steady(i, 2) * (h + 4 * r) + seconds * (14.0 + near * 26.0) * u;
			const double y = std::fmod(fall, h + 4 * r) - 2 * r;
			const double x =
				steady(i, 3) * w + std::sin(seconds * (0.5 + steady(i, 4)) + i) * (6 + near * 12) * u;
			QRadialGradient g(QPointF(x, y), r);
			g.setColorAt(0.0, withAlpha(Qt::white, 0.35 + near * 0.4));
			g.setColorAt(1.0, withAlpha(Qt::white, 0));
			p.setBrush(g);
			p.drawEllipse(QPointF(x, y), r, r);
		}
		break;
	}
	case Life::Light:
	default: {
		const double t = std::fmod(seconds, kCrossEvery);
		if (t < kCrossTakes) {
			const double u = t / kCrossTakes, eased = u * u * (3.0 - 2.0 * u);
			const double half = std::clamp(w * 0.16, h * 0.7, h * 2.4);
			band(p, size, -2 * half + (w + 4 * half) * eased, half, 0.13);
		}
		break;
	}
	}
	cutTo(p, shape_);
	p.end();
	if (life_ == Life::Glow && !accents_.isNull()) { // the lines breathe with the glow
		QImage lines(size, QImage::Format_ARGB32_Premultiplied);
		lines.fill(withAlpha(Qt::white, 0.12 - 0.12 * std::cos(seconds * 0.7)));
		{
			QPainter r(&lines);
			cutTo(r, accents_);
		}
		QPainter o(&image);
		o.drawImage(0, 0, lines);
	}
	if (opacity < 1.0) {
		QPainter o(&image);
		o.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		o.fillRect(image.rect(), withAlpha(Qt::black, opacity));
	}
	return image;
}

} // namespace laycue::motion
