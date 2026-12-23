#include "slides/slide-render.hpp"

#include <obs-module.h>

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace laycue::slides {

namespace {

constexpr double kPi = 3.14159265358979323846; // M_PI is not defined by default on MSVC

// The family name of each bundled typeface, filled in by loadSlideFonts() from what Qt reports.
QString g_families[kFontCount] = {QStringLiteral("Outfit"),
				  QStringLiteral("Barlow"),
				  QStringLiteral("Barlow Condensed"),
				  QStringLiteral("Libre Baskerville"),
				  QStringLiteral("Bebas Neue"),
				  QStringLiteral("Anton"),
				  QStringLiteral("Archivo"),
				  QStringLiteral("Playfair Display"),
				  QStringLiteral("Cormorant Garamond")};

// The typeface a slide is being drawn in (the slide is drawn on one thread at a time, so this is safe).
thread_local int t_font = int(Font::Modern);

QColor rgb(uint32_t c, int alpha = 255)
{
	return QColor(int((c >> 16) & 0xFF), int((c >> 8) & 0xFF), int(c & 0xFF), alpha);
}

QColor lighter(const QColor &c)
{
	return QColor::fromHsv(c.hsvHue() < 0 ? 0 : c.hsvHue(), std::max(0, c.hsvSaturation() - 70),
			       std::min(255, c.value() + 70));
}

// Part way from `a` to `b` (0 keeps a, 1 takes b), alpha and all.
QColor blendColour(const QColor &a, const QColor &b, double f)
{
	const double r = std::clamp(f, 0.0, 1.0);
	return QColor(int(a.red() + (b.red() - a.red()) * r + 0.5), int(a.green() + (b.green() - a.green()) * r + 0.5),
		      int(a.blue() + (b.blue() - a.blue()) * r + 0.5),
		      int(a.alpha() + (b.alpha() - a.alpha()) * r + 0.5));
}

// Dark text on a light accent, light text on a dark one.
QColor onColour(const QColor &c)
{
	return c.lightness() > 150 ? QColor(0x10, 0x12, 0x18) : QColor(Qt::white);
}

// The same for a gold or silver tab: a deep shade of the tab's own colour, or white on a dark one.
QColor engravedOn(const QColor &c)
{
	return qGray(c.rgb()) > 125 ? c.darker(500) : QColor(Qt::white);
}

// The tall display capitals and the serif only come in one weight each, so the others are not faked.
int weightFor(int wanted)
{
	if (t_font == int(Font::Display) || t_font == int(Font::Anton))
		return QFont::Normal;
	if (t_font == int(Font::Classic) || t_font == int(Font::Playfair) || t_font == int(Font::Cormorant))
		return wanted >= 700 ? QFont::Bold : QFont::Normal;
	return wanted;
}

QFont fontOf(double px, int weight)
{
	QFont f(g_families[std::clamp(t_font, 0, kFontCount - 1)]);
	f.setPixelSize(std::max(8, int(px)));
	f.setWeight(QFont::Weight(weightFor(weight)));
	return f;
}

Qt::Alignment horizontal(int align)
{
	if (align == int(Align::Left))
		return Qt::AlignLeft;
	return align == int(Align::Right) ? Qt::AlignRight : Qt::AlignHCenter;
}

// The line under or over the words (reference or song name) sits to the right, unless the words are on the left.
Qt::Alignment captionAlign(int align)
{
	return align == int(Align::Left) ? Qt::AlignLeft : Qt::AlignRight;
}

// Capitals set wide, the way broadcast lyric bars are lettered.
QFont spaced(QFont f, double percent)
{
	f.setLetterSpacing(QFont::PercentageSpacing, percent);
	return f;
}

// The biggest size (down to minPx) at which the text, wrapped, fits the box (letters set `spacing` percent apart).
QFont fitFont(const QString &text, const QRectF &box, double maxPx, double minPx, int weight, int align,
	      double spacing = 100.0)
{
	const int flags = int(horizontal(align) | Qt::AlignVCenter | Qt::TextWordWrap);
	// Song lines are written one per line: first try sizes (down to two thirds) at which none of them breaks.
	const QStringList lines = text.split(QLatin1Char('\n'));
	if (lines.size() > 1) {
		for (double px = maxPx; px > std::max(minPx, maxPx * 0.66); px -= 2.0) {
			const QFont f = spaced(fontOf(px, weight), spacing);
			const QFontMetricsF fm(f);
			bool whole = fm.lineSpacing() * lines.size() <= box.height();
			for (const QString &line : lines)
				whole = whole && fm.horizontalAdvance(line) <= box.width();
			if (whole)
				return f;
		}
	}
	for (double px = maxPx; px > minPx; px -= 2.0) {
		const QFont f = spaced(fontOf(px, weight), spacing);
		const QRectF need = QFontMetricsF(f).boundingRect(box, flags, text);
		if (need.height() <= box.height() && need.width() <= box.width() + 1.0)
			return f;
	}
	return spaced(fontOf(minPx, weight), spacing);
}

// The narrowest box (same height, same number of lines) the wrapped words fit in, kept to the side the words
// are aligned to: the lines come out even, so a verse never ends on one lonely word.
QRectF balancedBox(const QString &text, const QRectF &box, const QFont &font, int flags, int align)
{
	const QFontMetricsF fm(font);
	const double height = fm.boundingRect(box, flags, text).height();
	if (height < fm.lineSpacing() * 1.5)
		return box; // one line: nothing to balance
	double lo = box.width() * 0.5, hi = box.width();
	for (int i = 0; i < 12; ++i) {
		const double mid = (lo + hi) / 2.0;
		if (fm.boundingRect(QRectF(0, 0, mid, box.height()), flags, text).height() <= height + 0.5)
			hi = mid;
		else
			lo = mid;
	}
	const double w = std::min(box.width(), hi + 2.0);
	const double x = align == int(Align::Left)    ? box.left()
			 : align == int(Align::Right) ? box.right() - w
						      : box.center().x() - w / 2.0;
	return QRectF(x, box.top(), w, box.height());
}

// Words with a soft shadow, and an outline when nothing is behind them, so they read on any video. Returns where
// the words landed.
QRectF drawText(QPainter &p, const QRectF &area, const QString &text, const QFont &font, const QColor &colour,
		double scale, bool outline, int align)
{
	p.setFont(font);
	const int flags = int(horizontal(align) | Qt::AlignVCenter | Qt::TextWordWrap);
	const QRectF box = balancedBox(text, area, font, flags, align);
	const QColor shade = colour.lightness() > 128 ? QColor(0, 0, 0) : QColor(255, 255, 255);
	if (outline) {
		QColor o = shade;
		o.setAlpha(210);
		p.setPen(o);
		for (const QPointF offset : {QPointF(-2 * scale, 0), QPointF(2 * scale, 0), QPointF(0, -2 * scale),
					     QPointF(0, 2 * scale), QPointF(2 * scale, 3 * scale)})
			p.drawText(box.translated(offset), flags, text);
	} else {
		QColor s = shade;
		s.setAlpha(110);
		p.setPen(s);
		p.drawText(box.translated(0, 3 * scale), flags, text);
	}
	p.setPen(colour);
	p.drawText(box, flags, text);
	return QFontMetricsF(font).boundingRect(box, flags, text);
}

void drawCaption(QPainter &p, const QRectF &box, const QString &caption, double px, const QColor &colour,
		 Qt::Alignment align, double scale, bool outline)
{
	if (caption.isEmpty())
		return;
	p.setFont(fontOf(px, 700));
	p.setPen(QColor(0, 0, 0, outline ? 200 : 120));
	p.drawText(box.translated(0, 2 * scale), int(align | Qt::AlignVCenter), caption);
	p.setPen(colour);
	p.drawText(box, int(align | Qt::AlignVCenter), caption);
}

// ---- Textures -------------------------------------------------------------------------------------------------

// A steady pseudo-random 0..1: the same number for the same place every time, so nothing flickers.
double steady(int i, int salt)
{
	const double v = std::sin(i * 12.9898 + salt * 78.233) * 43758.5453;
	return v - std::floor(v);
}

// Fine speckle, made once and tiled.
const QImage &grainTile()
{
	static const QImage tile = [] {
		QImage t(256, 256, QImage::Format_ARGB32);
		uint32_t seed = 2463534242u;
		for (int y = 0; y < t.height(); ++y) {
			auto *line = reinterpret_cast<QRgb *>(t.scanLine(y));
			for (int x = 0; x < t.width(); ++x) {
				seed ^= seed << 13;
				seed ^= seed >> 17;
				seed ^= seed << 5;
				const int v = int(seed & 0xFF);
				line[x] = v > 127 ? qRgba(255, 255, 255, (v - 127) / 5) : qRgba(0, 0, 0, (127 - v) / 4);
			}
		}
		return t.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	}();
	return tile;
}

// The quiet drawing over a look's colours. `area` is already the painter's clip.
void drawTexture(QPainter &p, const QRectF &area, const SlideStyle &s, double k)
{
	const QColor accent = rgb(s.accent);
	p.save();
	p.setPen(Qt::NoPen);
	switch (Texture(s.texture)) {
	case Texture::Ribs: {
		// Upright ribs of glass: each one lit on its left edge and dark on its right.
		const double w = 34 * k;
		for (double x = area.left(); x < area.right(); x += w) {
			QLinearGradient g(x, 0, x + w, 0);
			g.setColorAt(0.0, QColor(255, 255, 255, 30));
			g.setColorAt(0.35, QColor(255, 255, 255, 4));
			g.setColorAt(1.0, QColor(0, 0, 0, 44));
			p.fillRect(QRectF(x, area.top(), w, area.height()), g);
		}
		break;
	}
	case Texture::Snow: {
		const int flakes = std::clamp(int(area.width() * area.height() / (5200 * k * k)), 24, 420);
		for (int i = 0; i < flakes; ++i) {
			const QPointF at(area.left() + steady(i, 1) * area.width(),
					 area.top() + steady(i, 2) * area.height());
			const double r = (1.6 + steady(i, 3) * steady(i, 3) * 9.0) * k;
			QRadialGradient g(at, r);
			g.setColorAt(0.0, QColor(255, 255, 255, 40 + int(steady(i, 4) * 110)));
			g.setColorAt(1.0, QColor(255, 255, 255, 0));
			p.setBrush(g);
			p.drawEllipse(at, r, r);
		}
		break;
	}
	case Texture::Gold: {
		// Specks of gold leaf, thicker toward the top edge and the two ends.
		const int specks = std::clamp(int(area.width() * area.height() / (2600 * k * k)), 40, 700);
		for (int i = 0; i < specks; ++i) {
			const double along = steady(i, 1);
			const double ends = std::abs(along - 0.5) * 2.0;
			if (steady(i, 5) > 0.25 + ends * 0.75)
				continue;
			const QPointF at(area.left() + along * area.width(),
					 area.top() + std::pow(steady(i, 2), 1.6) * area.height());
			const double r = (1.0 + steady(i, 3) * 3.2) * k;
			QColor c = steady(i, 6) > 0.6 ? lighter(accent) : accent;
			c.setAlpha(80 + int(steady(i, 4) * 170));
			p.setBrush(c);
			p.save();
			p.translate(at);
			p.rotate(steady(i, 7) * 180.0);
			p.drawRect(QRectF(-r, -r * 0.6, r * 2, r * 1.2));
			p.restore();
		}
		break;
	}
	case Texture::Rays: {
		const QPointF from(area.left() + area.width() * 0.5, area.top() - area.height() * 0.35);
		const double reach = std::hypot(area.width(), area.height() * 1.4);
		for (int i = 0; i < 17; ++i) {
			const double a = kPi * (0.04 + 0.92 * (i + steady(i, 1) * 0.7) / 17.0);
			const double half = 0.012 + steady(i, 2) * 0.035;
			QPolygonF ray;
			ray << from << from + QPointF(std::cos(a - half), std::sin(a - half)) * reach
			    << from + QPointF(std::cos(a + half), std::sin(a + half)) * reach;
			QRadialGradient g(from, reach * 0.8);
			QColor c = lighter(accent);
			c.setAlpha(46);
			g.setColorAt(0.0, c);
			c.setAlpha(0);
			g.setColorAt(1.0, c);
			p.setBrush(g);
			p.drawPolygon(ray);
		}
		break;
	}
	case Texture::Waves: {
		p.setBrush(Qt::NoBrush);
		for (int i = 0; i < 12; ++i) {
			QPainterPath wave;
			const double base = area.top() + area.height() * (0.1 + i * 0.075);
			wave.moveTo(area.left(), base);
			for (double x = 0; x <= area.width(); x += 12 * k)
				wave.lineTo(area.left() + x, base + std::sin(x / (190 * k) + i * 0.32) * 16 * k +
								     std::sin(x / (77 * k) + i * 0.6) * 5 * k);
			QColor c = lighter(accent);
			c.setAlpha(26 + i * 4);
			p.setPen(QPen(c, 1.6 * k));
			p.drawPath(wave);
		}
		break;
	}
	case Texture::Paper: {
		for (int i = 0; i < 90; ++i) {
			const QPointF at(area.left() + steady(i, 1) * area.width(),
					 area.top() + steady(i, 2) * area.height());
			const double a = steady(i, 3) * kPi, len = (10 + steady(i, 4) * 34) * k;
			p.setPen(QPen(i % 2 ? QColor(0, 0, 0, 16) : QColor(255, 255, 255, 26), 1.2 * k));
			p.drawLine(at, at + QPointF(std::cos(a), std::sin(a)) * len);
		}
		break;
	}
	case Texture::None:
	default:
		break;
	}
	if (s.texture == int(Texture::Grain) || s.texture == int(Texture::Paper)) {
		const QImage &tile = grainTile();
		for (double y = area.top(); y < area.bottom(); y += tile.height())
			for (double x = area.left(); x < area.right(); x += tile.width())
				p.drawImage(QPointF(x, y), tile);
	}
	p.restore();
}

// Paints the style's background into `area` (clipped to `shape` when given).
void paintFill(QPainter &p, const QRectF &area, const QPainterPath &shape, const SlideStyle &s, const QImage &picture,
	       double fadeTo = 0.32)
{
	p.save();
	if (!shape.isEmpty())
		p.setClipPath(shape);
	switch (Fill(s.fill)) {
	case Fill::None:
	case Fill::Moving: // drawn as its own moving layer under the slide (renderBackdrop)
		break;
	case Fill::Solid:
		p.fillRect(area, rgb(s.color1));
		break;
	case Fill::SeeThrough:
		p.fillRect(area, rgb(s.color1, 150));
		break;
	case Fill::Picture:
		if (!picture.isNull()) {
			const QSizeF size = picture.size().scaled(area.size().toSize(), Qt::KeepAspectRatioByExpanding);
			const QRectF target(area.center().x() - size.width() / 2.0,
					    area.center().y() - size.height() / 2.0, size.width(), size.height());
			p.drawImage(target, picture);
			// Darker, so the words always read: more on a slim bar, where the picture is cropped close to them.
			p.fillRect(area, QColor(0, 0, 0, s.layout == int(Layout::FullScreen) ? 70 : 128));
			break;
		}
		[[fallthrough]];
	case Fill::Gradient:
	default: {
		const QPointF end = s.direction == int(Direction::Down)     ? area.bottomLeft()
				    : s.direction == int(Direction::Across) ? area.topRight()
									    : area.bottomRight();
		QLinearGradient g(area.topLeft(), end);
		g.setColorAt(0, rgb(s.color1));
		g.setColorAt(1, rgb(s.color2));
		p.fillRect(area, g);
		break;
	}
	}
	if (s.fill != int(Fill::None) && s.texture != int(Texture::None)) {
		if (shape.isEmpty())
			p.setClipRect(area);
		drawTexture(p, area, s, p.viewport().height() / 1080.0);
	}
	p.restore();
	// A straight band (no shape, under half the screen tall) blends into what is behind it: its top takes
	// a third of the band to rise and its tail fades off, so no border line shows. A band that runs to the
	// bottom of the frame keeps its colour all the way down — the frame edge is already a clean ending.
	const QRectF viewport = p.viewport();
	if (shape.isEmpty() && area.height() < viewport.height() * 0.5) {
		const bool toBottom = area.bottom() >= viewport.bottom() - 0.5;
		QLinearGradient blend(QPointF(0, area.top()), QPointF(0, area.bottom()));
		blend.setColorAt(0.00, QColor(0, 0, 0, fadeTo > 0.0 ? 0 : 255));
		blend.setColorAt(std::clamp(fadeTo, 0.01, 0.5), QColor(0, 0, 0, 255));
		blend.setColorAt(0.88, QColor(0, 0, 0, 255));
		blend.setColorAt(1.00, QColor(0, 0, 0, toBottom ? 255 : 0));
		p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		p.fillRect(area, blend);
		p.setCompositionMode(QPainter::CompositionMode_SourceOver);
	}
}

// ---- Where everything goes -------------------------------------------------------------------------------

// The colours along the strip, shared by the still frame and the sweep's own base layer so the two always match:
// the line holds its colour through the middle, and at each end it eases quietly away instead of stopping dead.
// The fade follows a slow curve through many stops — nothing you can point at as a corner.
void accentStops(QGradient &g, const QColor &accent)
{
	const QColor half = lighter(accent);
	const auto at = [&](double pos, double alpha) {
		// The gentle brightening in the middle: the colour leans toward the lighter shade as it nears
		// the centre of the strip, and the ends keep the accent as it is.
		const double d = std::abs(pos - 0.5) / 0.5; // 0 in the middle, 1 at the ends
		QColor c = d < 1.0 ? blendColour(accent, half, 1.0 - d * d) : accent;
		c.setAlpha(int(accent.alpha() * alpha + 0.5));
		return c;
	};
	// In from the left: ease in over about a third of the strip, then hold.
	g.setColorAt(0.00, at(0.00, 0.0));
	g.setColorAt(0.02, at(0.02, 0.05));
	g.setColorAt(0.07, at(0.07, 0.20));
	g.setColorAt(0.14, at(0.14, 0.55));
	g.setColorAt(0.24, at(0.24, 0.92));
	g.setColorAt(0.34, at(0.34, 1.0));
	g.setColorAt(0.50, at(0.50, 1.0));
	// Out to the right: the same curve, mirrored.
	g.setColorAt(0.66, at(0.66, 1.0));
	g.setColorAt(0.76, at(0.76, 0.92));
	g.setColorAt(0.86, at(0.86, 0.55));
	g.setColorAt(0.93, at(0.93, 0.20));
	g.setColorAt(0.98, at(0.98, 0.05));
	g.setColorAt(1.00, at(1.00, 0.0));
}

// The accent line, as far as one still frame shows it: Flat is a plain colour, a Gradient runs along the strip
// (a vertical side rule takes a vertical gradient), None draws nothing. A Sweep shares this gradient as its base;
// its travelling light is a separate moving layer (accentLineRect and renderAccentLine).
void drawAccent(QPainter &p, const QRectF &strip, int mode, const QColor &accent)
{
	switch (AccentLine(mode)) {
	case AccentLine::None:
		return;
	case AccentLine::Flat:
		p.fillRect(strip, accent);
		return;
	default: {
		const bool horizontal = strip.width() >= strip.height();
		QLinearGradient g = horizontal ? QLinearGradient(strip.topLeft(), strip.topRight())
					       : QLinearGradient(strip.topLeft(), strip.bottomLeft());
		accentStops(g, accent);
		p.fillRect(strip, g);
		return;
	}
	}
}

struct Geometry {
	QRectF area;    // the shape behind the words
	QRectF text;    // the words
	QRectF caption; // the reference or song name, when it has a line of its own
	QRectF decor;   // the looping picture (empty when the style has none)
	double radius = 0.0;
	double maxPx = 60.0, minPx = 20.0;
	int weight = 600;
};

// Puts the looping picture at one end of `container` (opposite the words' side) and takes its room from `text`.
void placeDecor(Geometry &g, const SlideStyle &s, const QRectF &container, double size, double margin, bool narrowText)
{
	if (s.decor == int(Decor::None))
		return;
	const double top = container.center().y() - size / 2.0;
	if (s.align == int(Align::Right)) {
		g.decor = QRectF(container.left() + margin, top, size, size);
		if (narrowText) {
			g.text.setLeft(std::max(g.text.left(), g.decor.right() + margin * 0.6));
			// the reference stops short of the card too, when the two would otherwise meet
			if (g.caption.isValid() && g.caption.intersects(g.decor))
				g.caption.setLeft(std::max(g.caption.left(), g.decor.right() + margin * 0.6));
		}
	} else {
		g.decor = QRectF(container.right() - margin - size, top, size, size);
		if (narrowText) {
			g.text.setRight(std::min(g.text.right(), g.decor.left() - margin * 0.6));
			if (g.caption.isValid() && g.caption.intersects(g.decor))
				g.caption.setRight(std::min(g.caption.right(), g.decor.left() - margin * 0.6));
		}
	}
}

// ---- Strips, Ribbon and Laurel ---------------------------------------------------------------------------------

// The words as lines no wider than `width`: written lines are kept, and a line that is too long is broken between
// words.
QStringList wrapLines(const QString &text, const QFontMetricsF &fm, double width)
{
	QStringList out;
	for (const QString &written : text.split(QLatin1Char('\n'))) {
		const QStringList words = written.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
		QString line;
		for (const QString &word : words) {
			const QString tried = line.isEmpty() ? word : line + QLatin1Char(' ') + word;
			if (!line.isEmpty() && fm.horizontalAdvance(tried) > width) {
				out << line;
				line = word;
			} else {
				line = tried;
			}
		}
		if (!line.isEmpty())
			out << line;
	}
	return out;
}

// One bar per line, stacked up from the bottom: all the same width (the widest line's), the words centred in them.
// The song name or reference sits small above the top bar.
void drawStrips(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QString &caption,
		const QImage &picture, double k)
{
	const bool bare = s.fill == int(Fill::None);
	const QColor textColour = rgb(s.text), accent = rgb(s.accent);
	const double padX = 34 * k, padY = 9 * k, gap = 10 * k;
	const double room = g.area.width() - 2 * padX;
	// The biggest size at which the lines, each on its bar, fit the room (at most four bars).
	double px = g.maxPx;
	QFont font;
	QStringList lines;
	for (;; px -= 2.0) {
		font = spaced(fontOf(px, g.weight), 112);
		const QFontMetricsF fm(font);
		lines = wrapLines(text, fm, room);
		const double barH = fm.height() + 2 * padY;
		if (px <= g.minPx || (lines.size() <= 4 && lines.size() * (barH + gap) <= g.area.height()))
			break;
	}
	const QFontMetricsF fm(font);
	double widest = 0;
	for (const QString &line : lines)
		widest = std::max(widest, fm.horizontalAdvance(line));
	const double barW = std::min(g.area.width(), widest + 2 * padX);
	const double barH = fm.height() + 2 * padY;
	const double x = s.align == int(Align::Left)    ? g.area.left()
			 : s.align == int(Align::Right) ? g.area.right() - barW
							: g.area.center().x() - barW / 2.0;
	double y = g.area.bottom() - lines.size() * barH - (lines.size() - 1) * gap;
	if (!caption.isEmpty()) {
		const QRectF capBox(x, y - 40 * k, barW, 34 * k);
		drawCaption(p, capBox, caption, 24 * k, accent, horizontal(s.align), k, true);
	}
	for (const QString &line : lines) {
		const QRectF bar(x, y, barW, barH);
		if (!bare) {
			QPainterPath path;
			path.addRect(bar);
			paintFill(p, bar, path, s, picture);
		}
		p.setFont(font);
		if (bare) {
			drawText(p, bar, line, font, textColour, k, true, int(Align::Centre));
		} else {
			p.setPen(textColour);
			p.drawText(bar, Qt::AlignCenter, line);
		}
		y += barH + gap;
	}
}

// A glowing curve: wide faint strokes under a thin bright one.
void glowStroke(QPainter &p, const QPainterPath &path, const QColor &colour, double width)
{
	for (const double w : {width * 7, width * 4, width * 2}) {
		QColor c = colour;
		c.setAlpha(w > width * 5 ? 28 : w > width * 3 ? 60 : 130);
		p.strokePath(path, QPen(c, w, Qt::SolidLine, Qt::RoundCap));
	}
	p.strokePath(path, QPen(lighter(colour), width, Qt::SolidLine, Qt::RoundCap));
}

// The swooshes of the Ribbon: a few arcs that sweep up out of each end of the band.
void drawSwooshes(QPainter &p, const QRectF &band, double W, double k, const QColor &a, const QColor &b)
{
	p.save();
	for (int side = 0; side < 2; ++side) {
		const double dir = side == 0 ? 1.0 : -1.0;
		const double x0 = side == 0 ? 0.0 : W;
		for (int i = 0; i < 3; ++i) {
			QPainterPath path;
			const double lift = (46 + i * 26) * k, reach = W * (0.10 + i * 0.03);
			path.moveTo(x0, band.bottom() - (10 + i * 12) * k);
			path.cubicTo(x0 + dir * reach * 0.35, band.top() - lift, x0 + dir * reach * 0.75,
				     band.top() - lift * 0.4, x0 + dir * reach, band.top() + band.height() * 0.35);
			glowStroke(p, path, i == 1 ? b : a, (i == 0 ? 3.0 : 2.0) * k);
		}
	}
	p.restore();
}

// Soft circles of light (bokeh), the same every frame, thickest over the band and rising a little above it.
void drawBokeh(QPainter &p, const QRectF &band, double k, const QColor &a, const QColor &b)
{
	p.save();
	uint32_t seed = 12345u;
	auto next = [&seed]() {
		seed = seed * 1664525u + 1013904223u;
		return double((seed >> 8) & 0xFFFF) / 65535.0;
	};
	for (int i = 0; i < 70; ++i) {
		const double cx = band.left() + next() * band.width();
		// Most sit on the band; some float above its middle, like light rising.
		const double above = next();
		const double middle = 1.0 - std::abs(cx - band.center().x()) / (band.width() / 2.0);
		const double cy =
			band.bottom() - next() * band.height() - (above > 0.6 ? above * 120 * k * middle : 0.0);
		const double r = (14 + next() * 46) * k;
		QColor c = blendColour(a, b, next());
		QRadialGradient glow(QPointF(cx, cy), r);
		c.setAlpha(int(70 + next() * 90));
		glow.setColorAt(0, c);
		glow.setColorAt(0.7, QColor(c.red(), c.green(), c.blue(), c.alpha() / 2));
		glow.setColorAt(1, QColor(c.red(), c.green(), c.blue(), 0));
		p.setPen(Qt::NoPen);
		p.setBrush(glow);
		p.drawEllipse(QPointF(cx, cy), r, r);
	}
	p.restore();
}

// A laurel branch: a curved stem with paired leaves, opening away from the words. `mirror` flips it for the right.
void drawLaurel(QPainter &p, const QPointF &base, double size, bool mirror, const QColor &colour)
{
	p.save();
	p.translate(base);
	if (mirror)
		p.scale(-1, 1);
	QPainterPath stem;
	stem.moveTo(0, 0);
	stem.quadTo(-size * 0.55, -size * 0.25, -size * 0.45, -size);
	p.setPen(QPen(colour, std::max(1.5, size * 0.035), Qt::SolidLine, Qt::RoundCap));
	p.setBrush(Qt::NoBrush);
	p.drawPath(stem);
	p.setPen(Qt::NoPen);
	p.setBrush(colour);
	for (int i = 1; i <= 6; ++i) {
		const double t = i / 7.0;
		const QPointF at = stem.pointAtPercent(t);
		const double angle = stem.angleAtPercent(t);
		const double leaf = size * (0.30 - t * 0.10);
		for (const double side : {-1.0, 1.0}) {
			p.save();
			p.translate(at);
			p.rotate(-angle + side * 50);
			p.drawEllipse(QRectF(0, -leaf * 0.22, leaf, leaf * 0.44));
			p.restore();
		}
	}
	p.restore();
}

Geometry geometryOf(const SlideStyle &s, bool hasCaption, int W, int H)
{
	Geometry g;
	const double k = H / 1080.0;
	const double size = s.sizePercent / 100.0;
	switch (Layout(s.layout)) {
	case Layout::FullScreen: {
		g.area = QRectF(0, 0, W, H);
		g.text = QRectF(W * 0.08, H * 0.12, W * 0.84, H * 0.66);
		g.caption = QRectF(W * 0.08, H * 0.80, W * 0.84, H * 0.10);
		g.maxPx = 96 * k * size;
		g.minPx = 26 * k;
		g.weight = 700;
		placeDecor(g, s, QRectF(W * 0.04, H * 0.12, W * 0.92, H * 0.66), H * 0.34, W * 0.03, true);
		break;
	}
	case Layout::Card: {
		g.area = QRectF(W * 0.08, H * 0.665, W * 0.84, H * 0.28);
		g.radius = 22 * k;
		g.text = g.area.adjusted(40 * k, 30 * k, -40 * k, -22 * k);
		g.maxPx = 58 * k * size;
		g.minPx = 20 * k;
		placeDecor(g, s, g.area, g.area.height() * 0.78, 28 * k, true);
		break;
	}
	case Layout::Tab: {
		g.area = QRectF(W * 0.05, H * 0.73, W * 0.90, H * 0.21);
		g.radius = 8 * k;
		g.text = g.area.adjusted(40 * k, 22 * k, -40 * k, -22 * k);
		g.maxPx = 54 * k * size;
		g.minPx = 20 * k;
		placeDecor(g, s, g.area, g.area.height() * 0.82, 26 * k, true);
		break;
	}
	case Layout::Rule: {
		const double w = W * 0.64, h = H * 0.29;
		const double x = s.align == int(Align::Right)    ? W - W * 0.06 - w
				 : s.align == int(Align::Centre) ? (W - w) / 2.0
								 : W * 0.06;
		g.area = QRectF(x, H * 0.64, w, h);
		g.radius = 10 * k;
		const double room = (hasCaption ? 62 : 28) * k;
		g.text = QRectF(g.area.left() + 52 * k, g.area.top() + 22 * k, w - 92 * k, h - 22 * k - room);
		g.caption = QRectF(g.area.left() + 52 * k, g.area.bottom() - 56 * k, w - 92 * k, 40 * k);
		g.maxPx = 52 * k * size;
		g.minPx = 20 * k;
		if (s.decor != int(Decor::None)) {
			const double ds = H * 0.21;
			const double gap = W * 0.03;
			const double cy = g.area.center().y();
			g.decor = s.align == int(Align::Right) ? QRectF(g.area.left() - gap - ds, cy - ds / 2.0, ds, ds)
							       : QRectF(g.area.right() + gap, cy - ds / 2.0, ds, ds);
		}
		break;
	}
	case Layout::Quote: {
		g.area = QRectF(W * 0.12, H * 0.56, W * 0.76, H * 0.36);
		g.radius = 28 * k;
		const double room = (hasCaption ? 92 : 30) * k;
		g.text = QRectF(g.area.left() + 80 * k, g.area.top() + 50 * k, g.area.width() - 160 * k,
				g.area.height() - 50 * k - room);
		g.caption = QRectF(g.area.left() + 80 * k, g.area.bottom() - 70 * k, g.area.width() - 160 * k, 44 * k);
		g.maxPx = 56 * k * size;
		g.minPx = 20 * k;
		placeDecor(g, s, g.area, g.area.height() * 0.62, 34 * k, true);
		break;
	}
	case Layout::Split: {
		// [looping picture][reference][words], one strip low on the screen.
		const double h = H * 0.17, y = H * 0.77;
		double x = W * 0.06;
		if (s.decor != int(Decor::None)) {
			g.decor = QRectF(x, y, h, h);
			x += h;
		}
		g.caption = QRectF(x, y, W * 0.17, h);
		g.area = QRectF(g.caption.right(), y, W * 0.94 - g.caption.right(), h);
		g.text = g.area.adjusted(34 * k, 16 * k, -34 * k, -16 * k);
		g.maxPx = 52 * k * size;
		g.minPx = 18 * k;
		break;
	}
	case Layout::Torn: {
		g.area = QRectF(0, H * 0.78, W, H * 0.22);
		const double pad = H * 0.035;
		g.caption = QRectF(W * 0.04, g.area.top() + pad + 10 * k, W * 0.24, g.area.height() - 2 * pad - 10 * k);
		g.text = QRectF(W * 0.31 + 30 * k, g.caption.top() + 16 * k, W * 0.62 - 60 * k,
				g.caption.height() - 32 * k);
		g.maxPx = 46 * k * size;
		g.minPx = 18 * k;
		g.weight = 700;
		placeDecor(g, s, g.area, g.area.height() * 0.7, W * 0.012, true);
		break;
	}
	case Layout::Strips: {
		// The bars are measured from the words when drawn; this is the room they may take.
		g.area = QRectF(W * 0.08, H * 0.62, W * 0.84, H * 0.32);
		g.text = g.area;
		g.maxPx = 46 * k * size;
		g.minPx = 18 * k;
		g.weight = 800;
		break;
	}
	case Layout::Ribbon: {
		g.area = QRectF(0, H * 0.885, W, H * 0.115);
		g.text = g.area.adjusted(W * 0.19, 8 * k, -W * 0.19, -8 * k);
		g.maxPx = 40 * k * size;
		g.minPx = 16 * k;
		g.weight = 800;
		break;
	}
	case Layout::Laurel: {
		g.area = QRectF(0, H * 0.85, W, H * 0.15);
		g.text = g.area.adjusted(W * 0.22, 14 * k, -W * 0.22, -14 * k);
		g.maxPx = 38 * k * size;
		g.minPx = 16 * k;
		g.weight = 700;
		break;
	}
	case Layout::TabBar: {
		// A short verse gets a slim bar, a long one shrinks to fit: the bar itself never jumps about.
		g.area = QRectF(W * 0.053, H * 0.742, W * 0.915, H * 0.208);
		g.radius = 18 * k;
		g.text = QRectF(g.area.left() + 46 * k, g.area.top() + 28 * k, g.area.width() - 92 * k,
				g.area.height() - (hasCaption ? 84 : 52) * k);
		g.caption = QRectF(g.area.left() + 46 * k, g.area.bottom() - 52 * k, g.area.width() - 92 * k, 40 * k);
		g.maxPx = 50 * k * size;
		g.minPx = 18 * k;
		g.weight = 600;
		placeDecor(g, s, g.area, g.area.height() * 0.8, 24 * k, true);
		break;
	}
	case Layout::CutBar:
	case Layout::Notch: {
		// The bar is measured from the words when drawn; this is the room it may take.
		const bool notch = s.layout == int(Layout::Notch);
		g.area = QRectF(W * 0.08, H * 0.74, W * 0.84, H * 0.20);
		g.text = g.area.adjusted((notch ? 48 : 70) * k, 10 * k, (notch ? -84 : -70) * k, -10 * k);
		g.maxPx = (notch ? 44 : 50) * k * size;
		g.minPx = 18 * k;
		g.weight = notch ? 700 : 800;
		break;
	}
	case Layout::SidePanel: {
		const double w = W * 0.30, inset = W * 0.018;
		g.area = QRectF(s.align == int(Align::Right) ? W - inset - w : inset, H * 0.05, w, H * 0.90);
		g.radius = 20 * k;
		const double head = s.label.empty() ? 44 * k : 130 * k;
		g.text = QRectF(g.area.left() + 40 * k, g.area.top() + head, w - 80 * k,
				g.area.height() - head - (hasCaption ? 120 : 44) * k);
		g.caption = QRectF(g.area.left() + 40 * k, g.area.bottom() - 92 * k, w - 80 * k, 56 * k);
		g.maxPx = 60 * k * size;
		g.minPx = 20 * k;
		break;
	}
	case Layout::SideFade: {
		const double w = W * 0.38;
		g.area = QRectF(0, 0, W, H);
		g.text = QRectF(s.align == int(Align::Right) ? W * 0.94 - w : W * 0.06, H * 0.20, w, H * 0.56);
		g.caption = QRectF(g.text.left(), H * 0.80, w, 44 * k);
		g.maxPx = 54 * k * size;
		g.minPx = 20 * k;
		break;
	}
	case Layout::TopReference: {
		g.area = QRectF(0, H * 0.52, W, H * 0.48);
		g.text = QRectF(W * 0.14, H * 0.745, W * 0.72, H * 0.20);
		g.caption = QRectF(W * 0.14, H * 0.67, W * 0.72, H * 0.07);
		g.maxPx = 42 * k * size;
		g.minPx = 18 * k;
		break;
	}
	case Layout::LowerThird:
	default: {
		g.area = QRectF(0, H * 0.70, W, H * 0.25);
		const double room = hasCaption ? 76 : 40;
		g.text = QRectF(W * 0.06, g.area.top() + 22 * k, W * 0.88, g.area.height() - room * k);
		g.caption = QRectF(W * 0.06, g.area.bottom() - 52 * k, W * 0.88, 40 * k);
		g.maxPx = 62 * k * size;
		g.minPx = 20 * k;
		placeDecor(g, s, QRectF(W * 0.02, g.area.top(), W * 0.96, g.area.height()), g.area.height() * 0.84,
			   W * 0.02, true);
		break;
	}
	}
	return g;
}

// ---- The looping Bible pictures ------------------------------------------------------------------------------

double easeInOut(double t)
{
	t = std::clamp(t, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

// Soft light behind the picture that swells and fades.
void drawGlow(QPainter &p, const QPointF &centre, double radius, const QColor &accent, double strength)
{
	QRadialGradient g(centre, radius);
	QColor c = accent;
	c.setAlpha(int(std::clamp(strength, 0.0, 1.0) * 120));
	g.setColorAt(0.0, c);
	c.setAlpha(0);
	g.setColorAt(1.0, c);
	p.setPen(Qt::NoPen);
	p.setBrush(g);
	p.drawEllipse(centre, radius, radius);
}

// A few specks of light drifting upward, each on its own timing.
void drawSparkles(QPainter &p, const QRectF &box, double t, const QColor &accent)
{
	p.setPen(Qt::NoPen);
	for (int i = 0; i < 7; ++i) {
		const double period = 3.0 + 0.45 * i;
		const double u = std::fmod(t / period + i * 0.37, 1.0);
		const double x = box.left() + box.width() * (0.18 + 0.64 * std::fmod(i * 0.311 + 0.17, 1.0)) +
				 std::sin(u * 2.0 * kPi + i) * box.width() * 0.03;
		const double y = box.bottom() - u * box.height() * 0.95;
		const double r = box.width() * (0.012 + 0.008 * (i % 3));
		QColor c = lighter(accent);
		c.setAlpha(int(200 * std::sin(u * kPi)));
		p.setBrush(c);
		p.drawEllipse(QPointF(x, y), r, r);
	}
}

// Lines of unreadable words: short dashes of even ink, the way tiny text reads from a distance. Patterns
// come from fixed mixtures, so every frame paints the same page.
void drawWordRows(QPainter &p, const QRectF &box, int rows, double thickness, const QColor &ink)
{
	if (rows < 1 || box.width() < 2)
		return;
	p.setPen(QPen(ink, thickness, Qt::SolidLine, Qt::RoundCap));
	const double gap = box.height() / rows;
	for (int i = 0; i < rows; ++i) {
		const double y = box.top() + gap * (i + 0.42);
		const double x0 = box.left();
		const double limit = box.right();
		const int words = 3 + (i * 5 + 1) % 3;
		double x = x0;
		for (int word = 0; word < words && x < limit; ++word) {
			const double width = (limit - x0) * (0.08 + 0.10 * std::fmod((i + word * 2) * 0.377, 1.0));
			const double end = std::min(x + width, limit);
			p.drawLine(QPointF(x, y), QPointF(end, y));
			x = end + width * 0.38;
		}
	}
}

// An open Bible on a glow. Every few seconds the right-hand page turns over to the left, then it rests.
void drawOpenBible(QPainter &p, double S, double t, const QColor &accent)
{
	const double period = 3.4;
	const double u = std::fmod(t, period) / period;
	drawGlow(p, QPointF(S / 2, S * 0.53), S * 0.56, accent, 0.55 + 0.35 * std::sin(2.0 * kPi * t / 4.0));

	const double spine = S / 2, half = S * 0.43;
	const double top = S * 0.26, bottom = S * 0.80;
	const double lift = S * 0.035; // the outer edges sit a little higher than the spine
	const QColor cover = accent.darker(230);
	const QColor pageLight(250, 245, 230), pageShade(222, 212, 188);
	const QColor ink(88, 78, 84, 105);

	// The cover shows as a rim around the pages.
	QPainterPath rim;
	rim.moveTo(spine, top + S * 0.015);
	rim.lineTo(spine - half - S * 0.03, top - lift - S * 0.01);
	rim.lineTo(spine - half - S * 0.03, bottom - lift + S * 0.035);
	rim.lineTo(spine, bottom + S * 0.045);
	rim.lineTo(spine + half + S * 0.03, bottom - lift + S * 0.035);
	rim.lineTo(spine + half + S * 0.03, top - lift - S * 0.01);
	rim.closeSubpath();
	p.setPen(Qt::NoPen);
	p.setBrush(cover);
	p.drawPath(rim);

	// The block of sheets the pages sit on: a shaded strip beneath, where the pages have thickness.
	QPainterPath block;
	const double seg = S * 0.028;
	block.moveTo(spine, bottom + S * 0.01);
	block.quadTo(spine - half * 0.7, bottom - seg, spine - half - S * 0.02, bottom - lift + seg);
	block.quadTo(spine, bottom + S * 0.05, spine + half + S * 0.02, bottom - lift + seg);
	block.quadTo(spine + half * 0.7, bottom - seg, spine, bottom + S * 0.01);
	block.closeSubpath();
	QLinearGradient stack(QPointF(0, bottom - seg), QPointF(0, bottom + S * 0.055));
	stack.setColorAt(0.0, pageShade);
	stack.setColorAt(1.0, pageShade.darker(125));
	p.setPen(Qt::NoPen);
	p.setBrush(stack);
	p.drawPath(block);

	auto page = [&](double side, double width, double raise, bool shade) {
		// A page from the spine out to `width` (a share of half) on `side` (-1 left, +1 right).
		const double x = spine + side * half * width;
		QPainterPath poly;
		// The page bows a touch, so it never reads as a flat plank.
		poly.moveTo(spine, top);
		poly.quadTo(spine + side * half * width * 0.55, top - lift - raise * S * 0.05 - S * 0.012, x,
			    top - lift - raise * S * 0.05);
		poly.lineTo(x, bottom - lift);
		poly.quadTo(spine + side * half * width * 0.55, bottom + S * 0.012, spine, bottom);
		poly.closeSubpath();
		QLinearGradient g(QPointF(spine, 0), QPointF(x, 0));
		g.setColorAt(0.0, pageShade);
		g.setColorAt(0.35, shade ? pageShade : pageLight);
		g.setColorAt(1.0, shade ? pageShade.lighter(108) : pageLight);
		p.setBrush(g);
		p.setPen(QPen(QColor(0, 0, 0, 40), S * 0.004));
		p.drawPath(poly);
		// The passage: lines of tiny, unreadable words, straightened into the page's face.
		if (width > 0.25) {
			const double inset = half * width * 0.15;
			const double boxTop = top + (bottom - top) * 0.14;
			const double boxBottom = top + (bottom - top) * 0.86;
			drawWordRows(p,
				     QRectF(spine + side * inset, boxTop, half * width - inset * 2, boxBottom - boxTop),
				     9, S * 0.0055, ink);
		}
	};

	page(-1, 1.0, 0.0, false); // the left page
	page(+1, 1.0, 0.0, false); // the right page
	// The turning page: shrinks to the spine, then opens out on the left.
	const double turn = 0.38;
	if (u < turn) {
		const double a = easeInOut(u / turn) * kPi;
		const double c = std::cos(a);
		const double raise = std::sin(a);
		if (std::abs(c) > 0.02)
			page(c >= 0 ? +1 : -1, std::abs(c), raise, c < 0);
	}
	// The line down the middle.
	p.setPen(QPen(QColor(0, 0, 0, 70), S * 0.008));
	p.drawLine(QPointF(spine, top), QPointF(spine, bottom));
	drawSparkles(p, QRectF(S * 0.1, S * 0.05, S * 0.8, S * 0.5), t, accent);
}

// A closed Bible that floats, with a gold cross and slow rays of light turning behind it.
void drawGlowBible(QPainter &p, double S, double t, const QColor &accent)
{
	const QPointF centre(S / 2, S * 0.5);
	drawGlow(p, centre, S * 0.55, accent, 0.65 + 0.3 * std::sin(2.0 * kPi * t / 3.6));
	// Rays.
	p.save();
	p.translate(centre);
	p.rotate(t * 14.0);
	p.setPen(Qt::NoPen);
	for (int i = 0; i < 12; ++i) {
		QLinearGradient g(QPointF(0, 0), QPointF(S * 0.5, 0));
		QColor c = lighter(accent);
		c.setAlpha(i % 2 ? 70 : 36);
		g.setColorAt(0.2, c);
		c.setAlpha(0);
		g.setColorAt(1.0, c);
		p.setBrush(g);
		QPolygonF ray;
		ray << QPointF(0, 0) << QPointF(S * 0.5, -S * 0.07) << QPointF(S * 0.5, S * 0.07);
		p.drawPolygon(ray);
		p.rotate(30.0);
	}
	p.restore();

	const double bob = std::sin(2.0 * kPi * t / 3.5) * S * 0.03;
	const double w = S * 0.42, h = S * 0.58;
	const QRectF book(centre.x() - w / 2.0, centre.y() - h / 2.0 + bob, w, h);
	// A soft shadow under it.
	p.setBrush(QColor(0, 0, 0, int(70 - bob / S * 600)));
	p.drawEllipse(QPointF(centre.x(), S * 0.93), w * (0.55 - bob / S), S * 0.025);
	// The pages (a cream edge), then the cover.
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(246, 240, 224));
	p.drawRoundedRect(book.adjusted(w * 0.05, h * 0.02, w * 0.03, h * 0.015), S * 0.012, S * 0.012);
	QLinearGradient cover(book.topLeft(), book.bottomRight());
	cover.setColorAt(0.0, accent.darker(170));
	cover.setColorAt(1.0, accent.darker(300));
	p.setBrush(cover);
	p.drawRoundedRect(book, S * 0.022, S * 0.022);
	// The spine.
	p.setBrush(QColor(0, 0, 0, 70));
	p.drawRoundedRect(QRectF(book.left(), book.top(), w * 0.09, h), S * 0.022, S * 0.022);
	// The cross.
	const QColor gold = lighter(accent);
	p.setBrush(gold);
	const QPointF cc(book.center().x() + w * 0.04, book.top() + h * 0.4);
	p.drawRoundedRect(QRectF(cc.x() - w * 0.04, cc.y() - h * 0.2, w * 0.08, h * 0.4), S * 0.006, S * 0.006);
	p.drawRoundedRect(QRectF(cc.x() - w * 0.19, cc.y() - h * 0.1, w * 0.38, h * 0.075), S * 0.006, S * 0.006);
	// A band of light sliding over the cover.
	p.save();
	QPainterPath clip;
	clip.addRoundedRect(book, S * 0.022, S * 0.022);
	p.setClipPath(clip);
	const double slide = std::fmod(t / 4.0, 1.0);
	const double bx = book.left() - w * 0.6 + slide * w * 2.2;
	QLinearGradient sheen(QPointF(bx, book.top()), QPointF(bx + w * 0.5, book.bottom()));
	sheen.setColorAt(0.0, QColor(255, 255, 255, 0));
	sheen.setColorAt(0.5, QColor(255, 255, 255, 60));
	sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
	p.fillRect(book, sheen);
	p.restore();
	drawSparkles(p, QRectF(S * 0.1, S * 0.08, S * 0.8, S * 0.8), t, accent);
}

// Rays of light turning slowly about `centre`.
void drawRays(QPainter &p, const QPointF &centre, double length, double t, const QColor &accent, int count)
{
	p.save();
	p.translate(centre);
	p.rotate(t * 12.0);
	p.setPen(Qt::NoPen);
	for (int i = 0; i < count; ++i) {
		QLinearGradient g(QPointF(0, 0), QPointF(length, 0));
		QColor c = lighter(accent);
		c.setAlpha(i % 2 ? 70 : 36);
		g.setColorAt(0.15, c);
		c.setAlpha(0);
		g.setColorAt(1.0, c);
		p.setBrush(g);
		QPolygonF ray;
		ray << QPointF(0, 0) << QPointF(length, -length * 0.13) << QPointF(length, length * 0.13);
		p.drawPolygon(ray);
		p.rotate(360.0 / count);
	}
	p.restore();
}

// A scroll that slowly unrolls and rolls up again, its face carrying tiny unreadable words the way a
// distance-shot page reads.
void drawScroll(QPainter &p, double S, double t, const QColor &accent)
{
	drawGlow(p, QPointF(S / 2, S / 2), S * 0.52, accent, 0.5 + 0.3 * std::sin(2.0 * kPi * t / 4.0));
	const double open = 0.25 + 0.75 * (0.5 - 0.5 * std::cos(2.0 * kPi * t / 7.0));
	const double w = S * 0.6, full = S * 0.62, h = full * open;
	const double cx = S / 2, top = S / 2 - h / 2;
	// The paper: light in the middle, shaded toward the rods where it rolls under itself.
	QLinearGradient paper(QPointF(cx - w / 2, 0), QPointF(cx + w / 2, 0));
	paper.setColorAt(0.0, QColor(214, 196, 158));
	paper.setColorAt(0.18, QColor(248, 238, 214));
	paper.setColorAt(0.5, QColor(252, 244, 222));
	paper.setColorAt(0.82, QColor(248, 238, 214));
	paper.setColorAt(1.0, QColor(214, 196, 158));
	p.setPen(Qt::NoPen);
	p.setBrush(paper);
	p.drawRect(QRectF(cx - w / 2, top, w, h));
	// A soft crease where the paper bends, a little in from each rod.
	QLinearGradient crease(QPointF(cx - w * 0.34, 0), QPointF(cx - w * 0.24, 0));
	crease.setColorAt(0.0, QColor(0, 0, 0, 0));
	crease.setColorAt(0.5, QColor(120, 96, 60, 40));
	crease.setColorAt(1.0, QColor(0, 0, 0, 0));
	p.fillRect(QRectF(cx - w * 0.34, top, w * 0.10, h), crease);
	QLinearGradient crease2(QPointF(cx + w * 0.24, 0), QPointF(cx + w * 0.34, 0));
	crease2.setColorAt(0.0, QColor(0, 0, 0, 0));
	crease2.setColorAt(0.5, QColor(120, 96, 60, 40));
	crease2.setColorAt(1.0, QColor(0, 0, 0, 0));
	p.fillRect(QRectF(cx + w * 0.24, top, w * 0.10, h), crease2);
	// The passage: rows of unreadable words, kept clear of the curl.
	const QColor ink(88, 70, 46, 115);
	drawWordRows(p, QRectF(cx - w * 0.32, top + S * 0.06, w * 0.64, h - S * 0.10), 9, S * 0.0055, ink);
	for (const double y : {top, top + h}) {
		const QRectF rod(cx - w * 0.58, y - S * 0.04, w * 1.16, S * 0.08);
		QLinearGradient g(rod.topLeft(), rod.bottomLeft());
		g.setColorAt(0.0, accent.lighter(130));
		g.setColorAt(0.35, lighter(accent));
		g.setColorAt(0.55, accent);
		g.setColorAt(1.0, accent.darker(260));
		p.setPen(QPen(QColor(0, 0, 0, 50), S * 0.004));
		p.setBrush(g);
		p.drawRoundedRect(rod, S * 0.04, S * 0.04);
		p.setBrush(lighter(accent));
		p.drawEllipse(QPointF(rod.left(), rod.center().y()), S * 0.035, S * 0.035);
		p.drawEllipse(QPointF(rod.right(), rod.center().y()), S * 0.035, S * 0.035);
	}
	drawSparkles(p, QRectF(S * 0.1, S * 0.05, S * 0.8, S * 0.6), t, accent);
}

// A white dove gliding on the spot, wings beating slowly — each wing a fan of feathers, the near one over
// the body and the far one shaded behind it.
void drawDove(QPainter &p, double S, double t, const QColor &accent)
{
	drawGlow(p, QPointF(S / 2, S / 2), S * 0.52, accent, 0.55 + 0.3 * std::sin(2.0 * kPi * t / 3.0));
	const double bob = std::sin(2.0 * kPi * t / 2.8) * S * 0.04;
	const double beat = 0.5 + 0.5 * std::sin(2.0 * kPi * t / 1.2); // 0 wings down .. 1 wings up
	const QColor white(250, 250, 255), shade(206, 213, 232), quill(186, 194, 218);
	p.save();
	p.translate(S / 2, S / 2 + bob);
	p.setPen(Qt::NoPen);
	// One wing: a base sweep with three feathers fanned out from the shoulder. `lift` 0..1 sets the beat.
	auto wing = [&](double lift, const QColor &base, const QColor &feather, double dx) {
		// The base sweep, out and back — its outline follows the beat.
		QPainterPath path;
		path.moveTo(dx, 0);
		path.quadTo(dx - S * 0.12, -S * (0.08 + 0.3 * lift), dx - S * 0.38, -S * (0.03 + 0.27 * lift));
		path.quadTo(dx - S * 0.2, -S * 0.02, dx + S * 0.05, S * 0.05);
		path.closeSubpath();
		p.setBrush(base);
		p.drawPath(path);
		// The feathers: three quiet strokes on top of the sweep, widest apart at the tip.
		p.setBrush(Qt::NoBrush);
		for (int i = 0; i < 3; ++i) {
			const double f = (i - 1) / 2.0; // -1 .. 1 across the fan
			QPainterPath quillPath;
			const double x0 = dx - S * 0.05, y0 = S * 0.02;
			const double tipX = dx - S * (0.30 + 0.06 * lift) + f * S * 0.05;
			const double tipY = -S * (0.02 + 0.26 * lift) + f * S * 0.045 + S * 0.02;
			quillPath.moveTo(x0, y0);
			quillPath.quadTo((x0 + tipX) / 2 - S * 0.02, (y0 + tipY) / 2 - S * 0.02 * lift, tipX, tipY);
			quillPath.quadTo((x0 + tipX) / 2 - S * 0.02, (y0 + tipY) / 2 + S * 0.01, x0 + S * 0.03,
					 y0 + S * 0.015);
			p.setPen(QPen(feather, S * 0.012, Qt::SolidLine, Qt::RoundCap));
			p.drawPath(quillPath);
		}
	};
	wing(beat * 0.85, shade, quill, S * 0.05); // the far wing, shaded behind the body
	// Body, tail and head.
	p.setBrush(white);
	p.drawEllipse(QPointF(0, S * 0.05), S * 0.21, S * 0.085);
	// A quiet shade under the belly, so the body is round and not a flat capsule.
	QRadialGradient belly(QPointF(0, S * 0.09), S * 0.20);
	belly.setColorAt(0.0, QColor(214, 220, 238, 130));
	belly.setColorAt(1.0, QColor(214, 220, 238, 0));
	p.setBrush(belly);
	p.drawEllipse(QPointF(0, S * 0.09), S * 0.19, S * 0.07);
	p.setBrush(white);
	QPolygonF tail;
	tail << QPointF(-S * 0.17, S * 0.04) << QPointF(-S * 0.37, -S * 0.02) << QPointF(-S * 0.35, S * 0.13);
	p.drawPolygon(tail);
	p.drawEllipse(QPointF(S * 0.19, -S * 0.02), S * 0.07, S * 0.065);
	// A soft grey nape where the head meets the neck.
	p.setBrush(QColor(228, 232, 244));
	p.drawEllipse(QPointF(S * 0.15, S * 0.005), S * 0.045, S * 0.04);
	p.setBrush(lighter(accent));
	QPolygonF beak;
	beak << QPointF(S * 0.25, -S * 0.03) << QPointF(S * 0.32, -S * 0.005) << QPointF(S * 0.25, S * 0.01);
	p.drawPolygon(beak);
	p.setBrush(QColor(30, 30, 40));
	p.drawEllipse(QPointF(S * 0.205, -S * 0.035), S * 0.011, S * 0.011);
	wing(beat, white, quill, 0); // the near wing, over the body
	p.restore();
	drawSparkles(p, QRectF(S * 0.1, S * 0.1, S * 0.8, S * 0.8), t, accent);
}

// A gold cross in turning rays of light.
void drawCross(QPainter &p, double S, double t, const QColor &accent)
{
	const QPointF centre(S / 2, S / 2);
	drawGlow(p, centre, S * 0.55, accent, 0.6 + 0.35 * std::sin(2.0 * kPi * t / 3.0));
	drawRays(p, centre, S * 0.5, t, accent, 14);
	const double bw = S * 0.11;
	QPainterPath cross;
	cross.addRoundedRect(QRectF(S / 2 - bw / 2, S * 0.18, bw, S * 0.64), S * 0.015, S * 0.015);
	cross.addRoundedRect(QRectF(S / 2 - S * 0.21, S * 0.33, S * 0.42, bw), S * 0.015, S * 0.015);
	cross.setFillRule(Qt::WindingFill);
	QLinearGradient g(QPointF(S * 0.3, S * 0.18), QPointF(S * 0.7, S * 0.82));
	g.setColorAt(0.0, lighter(accent).lighter(115));
	g.setColorAt(0.5, accent);
	g.setColorAt(1.0, accent.darker(160));
	p.setPen(QPen(QColor(255, 255, 255, 120), S * 0.006));
	p.setBrush(g);
	p.drawPath(cross);
	// A band of light sliding down it.
	p.save();
	p.setClipPath(cross);
	const double y = S * (0.1 + std::fmod(t / 3.5, 1.0) * 0.9);
	QLinearGradient sheen(QPointF(0, y - S * 0.08), QPointF(0, y + S * 0.08));
	sheen.setColorAt(0.0, QColor(255, 255, 255, 0));
	sheen.setColorAt(0.5, QColor(255, 255, 255, 110));
	sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
	p.fillRect(QRectF(0, 0, S, S), sheen);
	p.restore();
	drawSparkles(p, QRectF(S * 0.1, S * 0.1, S * 0.8, S * 0.8), t, accent);
}

// A warm sky with the sun rising out of shimmering water: fills its whole square.
void drawSunrise(QPainter &p, double S, double t, const QColor &accent)
{
	QLinearGradient sky(QPointF(0, 0), QPointF(0, S));
	sky.setColorAt(0.0, lighter(accent));
	sky.setColorAt(0.55, QColor(255, 176, 72));
	sky.setColorAt(1.0, QColor(232, 104, 38));
	p.fillRect(QRectF(0, 0, S, S), sky);
	const QPointF sun(S / 2, S * 0.64 + std::sin(2.0 * kPi * t / 8.0) * S * 0.04);
	drawRays(p, sun, S * 0.7, t * 0.6, QColor(255, 240, 200), 16);
	QRadialGradient g(sun, S * 0.27);
	g.setColorAt(0.0, QColor(255, 252, 230));
	g.setColorAt(0.6, QColor(255, 214, 96));
	g.setColorAt(1.0, QColor(255, 150, 50));
	p.setPen(Qt::NoPen);
	p.setBrush(g);
	p.drawEllipse(sun, S * 0.26, S * 0.26);
	// Water over the lower part, with lines of light drifting across it.
	const double water = S * 0.74;
	QLinearGradient sea(QPointF(0, water), QPointF(0, S));
	sea.setColorAt(0.0, QColor(214, 96, 40, 235));
	sea.setColorAt(1.0, QColor(150, 54, 30, 245));
	p.fillRect(QRectF(0, water, S, S - water), sea);
	p.setPen(QPen(QColor(255, 236, 190, 160), S * 0.012, Qt::SolidLine, Qt::RoundCap));
	for (int i = 0; i < 4; ++i) {
		const double y = water + S * (0.04 + 0.05 * i);
		const double w = S * (0.32 - 0.06 * i);
		const double x = S / 2 - w / 2 + std::sin(t * (1.1 + 0.3 * i) + i) * S * 0.04;
		p.drawLine(QPointF(x, y), QPointF(x + w, y));
	}
	// The card's edges melt into the slide instead of ending on a straight border.
	p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
	for (int pass = 0; pass < 2; ++pass) {
		QLinearGradient edge = pass == 0 ? QLinearGradient(QPointF(0, 0), QPointF(S, 0))
						 : QLinearGradient(QPointF(0, 0), QPointF(0, S));
		edge.setColorAt(0.00, QColor(0, 0, 0, 0));
		edge.setColorAt(0.11, QColor(0, 0, 0, 255));
		edge.setColorAt(0.89, QColor(0, 0, 0, 255));
		edge.setColorAt(1.00, QColor(0, 0, 0, 0));
		p.fillRect(QRectF(0, 0, S, S), edge);
	}
	p.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

// One music note (single, or two joined by a beam) of height `size`, its head at the origin.
void drawNote(QPainter &p, double size, bool pair, const QColor &colour)
{
	p.setPen(Qt::NoPen);
	p.setBrush(colour);
	const double stem = size * 0.09;
	auto head = [&](double x) {
		p.save();
		p.translate(x, 0);
		p.rotate(-22);
		p.drawEllipse(QPointF(0, 0), size * 0.24, size * 0.17);
		p.restore();
		p.drawRect(QRectF(x + size * 0.17, -size * 0.95, stem, size * 0.95));
	};
	head(0);
	if (pair) {
		head(size * 0.62);
		p.drawRect(QRectF(size * 0.17, -size * 0.95, size * 0.62 + stem, size * 0.17));
	} else {
		QPainterPath flag;
		flag.moveTo(size * 0.17 + stem, -size * 0.95);
		flag.cubicTo(size * 0.45, -size * 0.75, size * 0.55, -size * 0.55, size * 0.4, -size * 0.35);
		flag.cubicTo(size * 0.45, -size * 0.55, size * 0.35, -size * 0.65, size * 0.17 + stem, -size * 0.7);
		flag.closeSubpath();
		p.drawPath(flag);
	}
}

// Music notes rising and swaying.
void drawNotes(QPainter &p, double S, double t, const QColor &accent)
{
	drawGlow(p, QPointF(S / 2, S * 0.6), S * 0.5, accent, 0.45 + 0.25 * std::sin(2.0 * kPi * t / 3.0));
	for (int i = 0; i < 6; ++i) {
		const double period = 4.0 + 0.6 * i;
		const double u = std::fmod(t / period + i * 0.23, 1.0);
		const double x =
			S * (0.18 + 0.6 * std::fmod(i * 0.37 + 0.11, 1.0)) + std::sin(u * 2.0 * kPi + i) * S * 0.06;
		const double y = S * (0.92 - 0.78 * u);
		const double size = S * (0.2 + 0.05 * (i % 2));
		QColor c = i % 2 ? accent : lighter(accent);
		c.setAlpha(int(255 * std::sin(u * kPi)));
		p.save();
		p.translate(x, y);
		p.rotate(std::sin(u * 2.0 * kPi + i) * 14.0);
		drawNote(p, size, i % 3 == 0, c);
		p.restore();
	}
}

// Equaliser bars that rise and fall with an imagined beat.
void drawEqualizer(QPainter &p, double S, double t, const QColor &accent)
{
	drawGlow(p, QPointF(S / 2, S * 0.62), S * 0.48, accent, 0.4 + 0.2 * std::sin(2.0 * kPi * t / 2.0));
	const int count = 7;
	const double barW = S * 0.075, gap = S * 0.035;
	const double left = (S - (count * barW + (count - 1) * gap)) / 2.0, base = S * 0.78;
	p.setPen(Qt::NoPen);
	for (int i = 0; i < count; ++i) {
		const double level = 0.6 * std::abs(std::sin(t * (2.1 + 0.37 * i) + i * 1.3)) +
				     0.4 * std::abs(std::sin(t * (3.3 + 0.21 * i) + i));
		const double h = S * (0.1 + 0.52 * level);
		const QRectF bar(left + i * (barW + gap), base - h, barW, h);
		QLinearGradient g(bar.bottomLeft(), bar.topLeft());
		g.setColorAt(0.0, accent);
		g.setColorAt(1.0, lighter(accent));
		p.setBrush(g);
		p.drawRoundedRect(bar, barW / 2, barW / 2);
		QColor shadow = accent; // a faint reflection underneath
		shadow.setAlpha(50);
		p.setBrush(shadow);
		p.drawRoundedRect(QRectF(bar.left(), base + S * 0.02, barW, h * 0.3), barW / 2, barW / 2);
	}
}

// A record turning, with a tone arm resting on it.
void drawVinyl(QPainter &p, double S, double t, const QColor &accent)
{
	drawGlow(p, QPointF(S * 0.46, S * 0.52), S * 0.5, accent, 0.35);
	const QPointF centre(S * 0.46, S * 0.52);
	const double R = S * 0.38;
	p.save();
	p.translate(centre);
	p.rotate(t * 140.0);
	QRadialGradient disc(QPointF(0, 0), R);
	disc.setColorAt(0.0, QColor(36, 36, 42));
	disc.setColorAt(1.0, QColor(8, 8, 12));
	p.setPen(Qt::NoPen);
	p.setBrush(disc);
	p.drawEllipse(QPointF(0, 0), R, R);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(255, 255, 255, 26), S * 0.004));
	for (int i = 1; i <= 6; ++i)
		p.drawEllipse(QPointF(0, 0), R * (0.42 + 0.09 * i), R * (0.42 + 0.09 * i));
	p.setPen(Qt::NoPen);
	p.setBrush(accent);
	p.drawEllipse(QPointF(0, 0), R * 0.34, R * 0.34);
	p.setBrush(lighter(accent));
	p.drawRect(QRectF(-R * 0.2, -R * 0.05, R * 0.4, R * 0.1)); // a mark on the label, so the turn shows
	p.setBrush(QColor(10, 10, 14));
	p.drawEllipse(QPointF(0, 0), R * 0.05, R * 0.05);
	p.restore();
	// Light on the vinyl that does not turn with it.
	QLinearGradient sheen(QPointF(centre.x() - R, centre.y() - R), QPointF(centre.x() + R, centre.y() + R));
	sheen.setColorAt(0.3, QColor(255, 255, 255, 0));
	sheen.setColorAt(0.5, QColor(255, 255, 255, 34));
	sheen.setColorAt(0.7, QColor(255, 255, 255, 0));
	QPainterPath round;
	round.addEllipse(centre, R, R);
	p.fillPath(round, sheen);
	// The tone arm.
	p.setPen(QPen(QColor(205, 208, 214), S * 0.022, Qt::SolidLine, Qt::RoundCap));
	p.drawLine(QPointF(S * 0.88, S * 0.12), QPointF(S * 0.7, S * 0.5));
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(230, 232, 238));
	p.drawEllipse(QPointF(S * 0.88, S * 0.12), S * 0.045, S * 0.045);
	p.drawRoundedRect(QRectF(S * 0.65, S * 0.48, S * 0.08, S * 0.06), S * 0.01, S * 0.01);
}

// The band of the Torn layout: a straight bottom and a ragged, torn-paper top edge.
QPainterPath tornPath(const QRectF &area, double k)
{
	QPainterPath path;
	path.moveTo(area.left(), area.bottom());
	const double step = 16 * k;
	int i = 0;
	for (double x = area.left(); x <= area.right() + step; x += step, ++i) {
		const double jag = std::sin(i * 12.9898) * 43758.5453;
		const double r = jag - std::floor(jag); // a steady pseudo-random 0..1 per point
		path.lineTo(std::min(x, area.right()), area.top() + (r - 0.5) * 14 * k + (i % 2 ? 4 * k : 0));
	}
	path.lineTo(area.right(), area.bottom());
	path.closeSubpath();
	return path;
}

// Where the moving colours go: low on the screen they rise from the bottom edge and fade out upward.
QRectF backdropArea(const SlideStyle &s, const Geometry &g, int W, int H)
{
	if (s.fill != int(Fill::Moving))
		return QRectF();
	if (s.layout == int(Layout::LowerThird))
		return QRectF(0, H * 0.48, W, H * 0.52);
	return g.area;
}

// ---- TabBar, CutBar, Notch, SidePanel, SideFade, TopReference -------------------------------------------------

// The round badge: the church's own logo cropped to a circle, or a small cross when none is chosen.
void drawBadge(QPainter &p, const QPointF &centre, double radius, const SlideStyle &s)
{
	static std::mutex mutex; // the panel and the picture both draw badges, on different threads
	static std::string loadedPath;
	static QImage loaded;
	QImage logo;
	if (!s.badge.empty()) {
		std::lock_guard<std::mutex> lock(mutex);
		if (loadedPath != s.badge) {
			loadedPath = s.badge;
			loaded = QImage(QString::fromStdString(s.badge));
			if (!loaded.isNull() && std::max(loaded.width(), loaded.height()) > 512)
				loaded = loaded.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
		logo = loaded;
	}
	const QColor accent = rgb(s.accent);
	p.save();
	p.setPen(Qt::NoPen);
	QRadialGradient face(centre - QPointF(radius * 0.3, radius * 0.4), radius * 1.7);
	face.setColorAt(0.0, lighter(accent));
	face.setColorAt(0.55, accent);
	face.setColorAt(1.0, accent.darker(170));
	p.setBrush(face);
	p.drawEllipse(centre, radius, radius);
	if (!logo.isNull()) {
		QPainterPath round;
		round.addEllipse(centre, radius * 0.94, radius * 0.94);
		p.setClipPath(round);
		const QSizeF size = QSizeF(logo.size()).scaled(radius * 1.88, radius * 1.88, Qt::KeepAspectRatio);
		p.drawImage(QRectF(centre.x() - size.width() / 2, centre.y() - size.height() / 2, size.width(),
				   size.height()),
			    logo);
	} else {
		const QColor ink = engravedOn(accent);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(ink, radius * 0.06));
		p.drawEllipse(centre, radius * 0.80, radius * 0.80);
		p.fillRect(QRectF(centre.x() - radius * 0.07, centre.y() - radius * 0.48, radius * 0.14, radius * 0.96),
			   ink);
		p.fillRect(QRectF(centre.x() - radius * 0.32, centre.y() - radius * 0.22, radius * 0.64, radius * 0.14),
			   ink);
	}
	p.restore();
}

void drawTabBar(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QFont &words,
		const QString &caption, const QImage &picture, double k)
{
	const bool bare = s.fill == int(Fill::None);
	const QColor accent = rgb(s.accent);
	QPainterPath bar;
	bar.addRoundedRect(g.area, g.radius, g.radius);
	paintFill(p, g.area, bar, s, picture);
	const QString label = QString::fromStdString(s.label).trimmed().toUpper();
	if (!label.isEmpty()) {
		const double tabH = 68 * k, badge = 52 * k;
		QFont f = spaced(fontOf(32 * k, 500), 122);
		const double tabW = QFontMetricsF(f).horizontalAdvance(label) + badge + 74 * k;
		const QRectF tab(g.area.left() + 8 * k, g.area.top() - tabH + 14 * k, tabW, tabH);
		QLinearGradient gold(tab.topLeft(), tab.topRight());
		gold.setColorAt(0.0, accent.darker(118));
		gold.setColorAt(0.45, lighter(accent));
		gold.setColorAt(1.0, accent.darker(108));
		QPainterPath shape;
		shape.addRoundedRect(tab, 4 * k, 4 * k);
		p.fillPath(shape, gold);
		p.setFont(f);
		p.setPen(engravedOn(accent));
		p.drawText(tab.adjusted(badge + 22 * k, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
		drawBadge(p, QPointF(tab.left() + 6 * k, tab.center().y() + 4 * k), badge, s);
	}
	drawText(p, g.text, text, words, rgb(s.text), k, bare, s.align);
	QColor reference = lighter(accent);
	drawCaption(p, g.caption, caption, 27 * k, reference, Qt::AlignRight, k, bare);
}

// A slim bar cut at an angle at both ends, with short dark stripes in two of its corners.
void drawCutBar(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QFont &words,
		const QImage &picture, double k)
{
	const bool bare = s.fill == int(Fill::None);
	// As wide as the words need, so a short line sits on a short bar.
	const QRectF need = QFontMetricsF(words).boundingRect(
		g.text, int(horizontal(s.align) | Qt::AlignVCenter | Qt::TextWordWrap), text);
	const double w = std::clamp(need.width() + 190 * k, 420 * k, g.area.width());
	const double x = s.align == int(Align::Left)    ? g.area.left()
			 : s.align == int(Align::Right) ? g.area.right() - w
							: g.area.center().x() - w / 2.0;
	const double h = std::clamp(need.height() + 40 * k, 84 * k, g.area.height());
	const QRectF bar(x, g.area.bottom() - h, w, h);
	const double cut = 30 * k;
	QPainterPath shape;
	shape.moveTo(bar.left() + cut, bar.top());
	shape.lineTo(bar.right(), bar.top());
	shape.lineTo(bar.right(), bar.bottom() - cut);
	shape.lineTo(bar.right() - cut, bar.bottom());
	shape.lineTo(bar.left(), bar.bottom());
	shape.lineTo(bar.left(), bar.top() + cut);
	shape.closeSubpath();
	paintFill(p, bar, shape, s, picture);
	if (!bare) {
		p.save();
		p.setClipPath(shape);
		const QColor stripe = rgb(s.accent);
		for (int i = 0; i < 3; ++i) {
			const double at = (52 + i * 20) * k;
			p.setPen(QPen(stripe, 8 * k));
			p.drawLine(bar.topLeft() + QPointF(-10 * k, at), bar.topLeft() + QPointF(at, -10 * k));
			p.drawLine(bar.bottomRight() - QPointF(-10 * k, at), bar.bottomRight() - QPointF(at, -10 * k));
		}
		p.restore();
	}
	drawText(p, bar.adjusted(70 * k, 6 * k, -70 * k, -6 * k), text, words, rgb(s.text), k, bare, s.align);
}

// A slim bar whose right end sweeps down in a curve, with a thin line of the second colour along that curve.
void drawNotch(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QFont &words,
	       const QImage &picture, double k)
{
	const bool bare = s.fill == int(Fill::None);
	const QRectF need = QFontMetricsF(words).boundingRect(
		g.text, int(horizontal(s.align) | Qt::AlignVCenter | Qt::TextWordWrap), text);
	const double w = std::clamp(need.width() + 220 * k, 460 * k, g.area.width());
	const double h = std::clamp(need.height() + 36 * k, 80 * k, g.area.height());
	const double x = s.align == int(Align::Left)    ? g.area.left()
			 : s.align == int(Align::Right) ? g.area.right() - w
							: g.area.center().x() - w / 2.0;
	const QRectF bar(x, g.area.bottom() - h, w, h);
	const double curve = 84 * k, r = 10 * k;
	const auto outline = [&](double grow) {
		QPainterPath path;
		path.moveTo(bar.left() + r, bar.top());
		path.lineTo(bar.right() - curve + grow, bar.top());
		path.cubicTo(bar.right() - curve * 0.35 + grow, bar.top(), bar.right() - curve * 0.55 + grow,
			     bar.bottom(), bar.right() + grow, bar.bottom());
		path.lineTo(bar.left() + r, bar.bottom());
		path.quadTo(bar.left(), bar.bottom(), bar.left(), bar.bottom() - r);
		path.lineTo(bar.left(), bar.top() + r);
		path.quadTo(bar.left(), bar.top(), bar.left() + r, bar.top());
		path.closeSubpath();
		return path;
	};
	if (!bare)
		p.fillPath(outline(12 * k), rgb(s.accent));
	paintFill(p, bar, outline(0), s, picture);
	drawText(p, bar.adjusted(48 * k, 4 * k, -curve, -4 * k), text, words, rgb(s.text), k, bare, s.align);
}

void drawSidePanel(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QFont &words,
		   const QString &caption, const QImage &picture, double k)
{
	const bool bare = s.fill == int(Fill::None);
	const QColor accent = rgb(s.accent);
	QPainterPath panel;
	panel.addRoundedRect(g.area, g.radius, g.radius);
	paintFill(p, g.area, panel, s, picture);
	const QString label = QString::fromStdString(s.label).trimmed().toUpper();
	if (!label.isEmpty()) {
		const QRectF head(g.area.left(), g.area.top(), g.area.width(), 92 * k);
		p.save();
		p.setClipPath(panel);
		p.fillRect(head, accent);
		p.restore();
		const QRectF room = head.adjusted(20 * k, 0, -20 * k, 0);
		p.setFont(fitFont(label, room, 40 * k, 18 * k, 700, int(Align::Centre), 114));
		p.setPen(engravedOn(accent));
		p.drawText(room, Qt::AlignCenter, label);
	}
	drawText(p, g.text, text, words, rgb(s.text), k, bare, s.align);
	drawCaption(p, g.caption, caption, 32 * k, accent, horizontal(s.align), k, bare);
}

// The picture darkens softly from the words' side. No box: only light and dark.
void drawSideFade(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QFont &words,
		  const QString &caption, int W, int H, double k)
{
	const bool right = s.align == int(Align::Right);
	const bool bare = s.fill == int(Fill::None);
	if (!bare) {
		const double reach = W * 0.62;
		QLinearGradient dark(right ? W : 0, 0, right ? W - reach : reach, 0);
		QColor c = rgb(s.color1);
		for (const auto &[at, alpha] : {std::pair<double, int>{0.0, 225}, {0.35, 185}, {0.7, 70}, {1.0, 0}}) {
			c.setAlpha(alpha);
			dark.setColorAt(at, c);
		}
		p.fillRect(QRectF(0, 0, W, H), dark);
	}
	const int side = right ? int(Align::Right) : int(Align::Left);
	const QRectF placed = drawText(p, g.text, text, words, rgb(s.text), k, bare, side);
	const double y = placed.bottom() + 22 * k;
	if (!bare && s.line != int(AccentLine::None))
		p.fillRect(QRectF(right ? g.text.right() - 70 * k : g.text.left(), y, 70 * k, 5 * k), rgb(s.accent));
	drawCaption(p, QRectF(g.text.left(), y + 16 * k, g.text.width(), 44 * k), caption, 30 * k, rgb(s.accent),
		    right ? Qt::AlignRight : Qt::AlignLeft, k, bare);
}

void drawTopReference(QPainter &p, const Geometry &g, const SlideStyle &s, const QString &text, const QFont &words,
		      const QString &caption, int W, int H, double k)
{
	const bool bare = s.fill == int(Fill::None);
	if (!bare) {
		const double top = H * 0.52;
		QLinearGradient dark(0, top, 0, H);
		QColor c = rgb(s.color1);
		for (const auto &[at, alpha] : {std::pair<double, int>{0.0, 0}, {0.35, 90}, {0.7, 205}, {1.0, 245}}) {
			c.setAlpha(alpha);
			dark.setColorAt(at, c);
		}
		p.fillRect(QRectF(0, top, W, H - top), dark);
	}
	const QRectF placed = drawText(p, g.text, text, words, rgb(s.text), k, bare, s.align);
	// The reference rides just above the first line, wherever a short or long verse puts it.
	const QRectF ref(g.text.left(), placed.top() - 74 * k, g.text.width(), 62 * k);
	drawCaption(p, ref, caption.toUpper(), 46 * k, rgb(s.accent), horizontal(s.align), k, bare);
}

} // namespace

void loadSlideFonts()
{
	static bool loaded = false;
	if (loaded)
		return;
	loaded = true;
	// The files of each typeface, in the order of the Font enum.
	const std::vector<std::vector<const char *>> files = {
		{"fonts/Outfit-SemiBold.ttf", "fonts/Outfit-Bold.ttf"},
		{"fonts/Barlow-Regular.ttf", "fonts/Barlow-SemiBold.ttf"},
		{"fonts/BarlowCondensed-SemiBold.ttf", "fonts/BarlowCondensed-Bold.ttf"},
		{"fonts/LibreBaskerville.ttf", "fonts/LibreBaskerville-Italic.ttf"},
		{"fonts/BebasNeue-Regular.ttf"},
		{"fonts/Anton-Regular.ttf"},
		{"fonts/Archivo.ttf"},
		{"fonts/PlayfairDisplay.ttf"},
		{"fonts/CormorantGaramond.ttf"},
	};
	for (size_t f = 0; f < files.size() && f < size_t(kFontCount); ++f) {
		for (const char *file : files[f]) {
			char *path = obs_module_file(file);
			if (!path)
				continue;
			const int id = QFontDatabase::addApplicationFont(QString::fromUtf8(path));
			bfree(path);
			const QStringList families = QFontDatabase::applicationFontFamilies(id);
			if (!families.isEmpty())
				g_families[f] = families.front();
		}
	}
}

QString applyCase(const QString &text, TextCase textCase)
{
	if (textCase == TextCase::Upper)
		return text.toUpper();
	if (textCase != TextCase::FirstLetter)
		return text;
	QStringList lines = text.split(QLatin1Char('\n'));
	for (QString &line : lines) {
		for (int i = 0; i < line.size(); ++i) {
			if (line[i].isLetter()) {
				line[i] = line[i].toUpper();
				break;
			}
		}
	}
	return lines.join(QLatin1Char('\n'));
}

QRect decorRect(const SlideStyle &style, int canvasWidth, int canvasHeight)
{
	SlideStyle s = style;
	sanitize(s);
	const Geometry g = geometryOf(s, true, std::max(16, canvasWidth), std::max(16, canvasHeight));
	return g.decor.isEmpty() ? QRect() : g.decor.toAlignedRect();
}

QImage renderDecor(const SlideStyle &style, double seconds, const QSize &size, double opacity)
{
	QImage image(std::max(8, size.width()), std::max(8, size.height()), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	if (style.decor == int(Decor::None) || opacity <= 0.0)
		return image;
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.setOpacity(std::clamp(opacity, 0.0, 1.0));
	const double S = std::min(image.width(), image.height());
	const QColor accent = rgb(style.accent);
	switch (Decor(style.decor)) {
	case Decor::OpenBible:
		drawOpenBible(p, S, seconds, accent);
		break;
	case Decor::GlowBible:
		drawGlowBible(p, S, seconds, accent);
		break;
	case Decor::Scroll:
		drawScroll(p, S, seconds, accent);
		break;
	case Decor::Dove:
		drawDove(p, S, seconds, accent);
		break;
	case Decor::Cross:
		drawCross(p, S, seconds, accent);
		break;
	case Decor::Sunrise:
		drawSunrise(p, S, seconds, accent);
		break;
	case Decor::Notes:
		drawNotes(p, S, seconds, accent);
		break;
	case Decor::Equalizer:
		drawEqualizer(p, S, seconds, accent);
		break;
	case Decor::Vinyl:
		drawVinyl(p, S, seconds, accent);
		break;
	case Decor::None:
	default:
		break;
	}
	return image;
}

QRect backdropRect(const SlideStyle &style, int canvasWidth, int canvasHeight)
{
	SlideStyle s = style;
	sanitize(s);
	const int W = std::max(16, canvasWidth), H = std::max(16, canvasHeight);
	const QRectF area = backdropArea(s, geometryOf(s, true, W, H), W, H);
	return area.isEmpty() ? QRect() : area.toAlignedRect();
}

QImage renderBackdrop(const SlideStyle &style, double seconds, int canvasWidth, int canvasHeight, double scale,
		      double opacity)
{
	SlideStyle s = style;
	sanitize(s);
	const int W = std::max(16, canvasWidth), H = std::max(16, canvasHeight);
	const Geometry g = geometryOf(s, true, W, H);
	const QRectF area = backdropArea(s, g, W, H);
	if (area.isEmpty() || opacity <= 0.0)
		return QImage();
	const int w = std::max(8, int(std::ceil(area.width() * scale)));
	const int h = std::max(8, int(std::ceil(area.height() * scale)));
	QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
	image.fill(rgb(s.color1));
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	// Three soft patches of colour, each drifting on its own slow path.
	const QColor colours[3] = {rgb(s.color2), rgb(s.color3), lighter(rgb(s.color2))};
	const double big = std::max(w, h);
	for (int i = 0; i < 3; ++i) {
		const QPointF centre(w * (0.5 + 0.42 * std::sin(seconds * 0.13 * (i + 1) + i * 2.1)),
				     h * (0.62 + 0.32 * std::sin(seconds * 0.09 * (i + 2) + i)));
		const double radius = big * (0.5 + 0.08 * std::sin(seconds * 0.2 + i));
		QRadialGradient blob(centre, radius);
		QColor c = colours[i];
		c.setAlpha(i == 2 ? 120 : 230);
		blob.setColorAt(0.0, c);
		c.setAlpha(0);
		blob.setColorAt(1.0, c);
		p.setBrush(blob);
		p.drawRect(image.rect());
	}
	// The shape: low on the screen it rises from the bottom and fades out upward; otherwise it takes the slide's shape.
	p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
	if (s.layout == int(Layout::LowerThird)) {
		QLinearGradient fade(QPointF(0, 0), QPointF(0, h));
		fade.setColorAt(0.0, QColor(0, 0, 0, 0));
		fade.setColorAt(0.5, QColor(0, 0, 0, 225));
		fade.setColorAt(1.0, QColor(0, 0, 0, 255));
		p.fillRect(image.rect(), fade);
	} else if (s.layout != int(Layout::FullScreen)) {
		QImage mask(w, h, QImage::Format_ARGB32_Premultiplied);
		mask.fill(Qt::transparent);
		{
			QPainter m(&mask);
			m.setRenderHint(QPainter::Antialiasing, true);
			m.scale(scale, scale);
			m.translate(-area.topLeft());
			QPainterPath shape;
			if (s.layout == int(Layout::Torn))
				shape = tornPath(area, H / 1080.0);
			else
				shape.addRoundedRect(area, g.radius, g.radius);
			m.fillPath(shape, QColor(0, 0, 0));
		}
		p.drawImage(0, 0, mask);
	}
	if (opacity < 1.0)
		p.fillRect(image.rect(), QColor(0, 0, 0, int(255 * std::clamp(opacity, 0.0, 1.0))));
	return image;
}

QImage renderSlide(const SlideRequest &r)
{
	const int W = std::max(16, r.canvasWidth), H = std::max(16, r.canvasHeight);
	QImage image(W, H, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	if (!r.backgroundOnly && r.text.trimmed().isEmpty() && r.caption.trimmed().isEmpty())
		return image;
	SlideStyle s = r.style;
	sanitize(s);
	if (s.fill == int(Fill::Picture) && r.picture.isNull())
		s.fill = int(Fill::Gradient);
	t_font = s.font;
	const double k = H / 1080.0; // canvas scale
	const QString text = capitalsOnly(s.font) ? r.text.toUpper() : applyCase(r.text, TextCase(s.textCase));
	const QColor textColour = rgb(s.text), accent = rgb(s.accent);
	const bool bare = s.fill == int(Fill::None);
	const bool hasCaption = !r.caption.isEmpty();
	const Geometry g = geometryOf(s, hasCaption, W, H);

	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::TextAntialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	const QFont words = fitFont(text, g.text, g.maxPx, g.minPx, g.weight, s.align);

	switch (Layout(s.layout)) {
	case Layout::FullScreen: {
		paintFill(p, g.area, QPainterPath(), s, r.picture);
		if (r.backgroundOnly)
			break;
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		drawCaption(p, g.caption, r.caption, (r.part ? 68 : 50) * k, accent, captionAlign(s.align), k, bare);
		break;
	}
	case Layout::Card: {
		QPainterPath path;
		path.addRoundedRect(g.area, g.radius, g.radius);
		paintFill(p, g.area, path, s, r.picture);
		if (!bare && s.line != int(AccentLine::None)) {
			QPen pen;
			if (s.line == int(AccentLine::Flat)) {
				pen.setColor(accent);
			} else {
				QLinearGradient edge(g.area.topLeft(), g.area.bottomRight());
				edge.setColorAt(0, lighter(accent));
				edge.setColorAt(0.5, accent);
				edge.setColorAt(1, lighter(accent));
				pen.setColor(accent);
				pen.setBrush(QBrush(edge));
			}
			pen.setWidthF(4 * k);
			p.setPen(pen);
			p.drawPath(path);
		}
		if (hasCaption) {
			p.setFont(fontOf(26 * k, 700));
			const double pillW = QFontMetricsF(p.font()).horizontalAdvance(r.caption) + 36 * k;
			const double left = s.align == int(Align::Right) ? g.area.right() - 28 * k - pillW
									 : g.area.left() + 28 * k;
			const QRectF pill(left, g.area.top() - 20 * k, pillW, 40 * k);
			QPainterPath pp;
			pp.addRoundedRect(pill, 20 * k, 20 * k);
			p.fillPath(pp, accent);
			p.setPen(engravedOn(accent));
			p.drawText(pill, Qt::AlignCenter, r.caption);
		}
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		break;
	}
	case Layout::Tab: {
		QPainterPath path;
		path.addRoundedRect(g.area, g.radius, g.radius);
		paintFill(p, g.area, path, s, r.picture);
		if (hasCaption) {
			QFont tabFont = fontOf(34 * k, 800);
			tabFont.setItalic(true);
			const double tabW = QFontMetricsF(tabFont).horizontalAdvance(r.caption) + 56 * k;
			const double left = s.align == int(Align::Right) ? g.area.right() - 28 * k - tabW
									 : g.area.left() + 28 * k;
			const QRectF tab(left, g.area.top() - 52 * k, tabW, 52 * k);
			QLinearGradient tg(tab.topLeft(), tab.bottomRight());
			tg.setColorAt(0, lighter(accent));
			tg.setColorAt(0.35, accent);
			tg.setColorAt(1, accent.darker(130));
			p.fillRect(tab, tg);
			p.setFont(tabFont);
			p.setPen(engravedOn(accent));
			p.drawText(tab, Qt::AlignCenter, r.caption);
		}
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		break;
	}
	case Layout::Split: {
		if (!g.decor.isEmpty())
			p.fillRect(g.decor, rgb(s.color2)); // behind the looping picture
		p.fillRect(g.caption, accent);
		paintFill(p, g.area, QPainterPath(), s, r.picture);
		if (hasCaption) {
			const QRectF box = g.caption.adjusted(22 * k, 12 * k, -22 * k, -12 * k);
			QFont ref = fitFont(r.caption, box, 46 * k, 16 * k, 700, int(Align::Left));
			ref.setItalic(true);
			p.setFont(ref);
			p.setPen(engravedOn(accent));
			p.drawText(box, int(Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap), r.caption);
		}
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		break;
	}
	case Layout::Torn: {
		const QPainterPath band = tornPath(g.area, k);
		paintFill(p, g.area.adjusted(0, -14 * k, 0, 0), band, s, r.picture);
		// Fine contour lines in the corner, like a map.
		p.save();
		p.setClipPath(band);
		QColor line = lighter(accent);
		line.setAlpha(80);
		p.setPen(QPen(line, 2 * k));
		p.setBrush(Qt::NoBrush);
		for (int i = 0; i < 7; ++i)
			p.drawEllipse(QPointF(W * 0.97, g.area.top() + g.area.height() * 0.3), (60 + i * 38) * k,
				      (40 + i * 26) * k);
		p.restore();
		const QColor boxColour(10, 10, 16, 225);
		p.fillRect(g.caption, boxColour);
		p.fillRect(g.text.adjusted(-30 * k, -16 * k, 30 * k, 16 * k), boxColour);
		if (hasCaption) {
			const QRectF box = g.caption.adjusted(20 * k, 8 * k, -20 * k, -8 * k);
			const QString ref = r.caption.toUpper();
			p.setFont(fitFont(ref, box, 64 * k, 18 * k, 800, int(Align::Left)));
			p.setPen(lighter(accent));
			p.drawText(box, int(Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap), ref);
		}
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		break;
	}
	case Layout::Rule: {
		QPainterPath path;
		path.addRoundedRect(g.area, g.radius, g.radius);
		paintFill(p, g.area, path, s, r.picture);
		if (s.align == int(Align::Right))
			drawAccent(p, QRectF(g.area.right() - 10 * k, g.area.top(), 10 * k, g.area.height()), s.line,
				   accent);
		else if (s.align == int(Align::Centre))
			drawAccent(p, QRectF(g.area.left(), g.area.top(), g.area.width(), 8 * k), s.line, accent);
		else
			drawAccent(p, QRectF(g.area.left(), g.area.top(), 10 * k, g.area.height()), s.line, accent);
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		drawCaption(p, g.caption, r.caption, 30 * k, accent, horizontal(s.align), k, bare);
		break;
	}
	case Layout::Quote: {
		QPainterPath path;
		path.addRoundedRect(g.area, g.radius, g.radius);
		paintFill(p, g.area, path, s, r.picture);
		const QRectF placed = drawText(p, g.text, text, words, textColour, k, bare, s.align);
		// The large opening quotation mark, just above and before the first word (after the last one when
		// the words sit on the right), never outside the card.
		p.setFont(fontOf(150 * k, 700));
		QColor markColour = accent;
		markColour.setAlpha(bare ? 255 : 230);
		p.setPen(markColour);
		const double markW = 110 * k, markH = 130 * k;
		const double top = std::max(g.area.top() - 40 * k, placed.top() - 92 * k);
		if (s.align != int(Align::Right)) {
			const double left = std::max(g.area.left() + 12 * k, placed.left() - markW + 10 * k);
			p.drawText(QRectF(left, top, markW, markH), Qt::AlignLeft | Qt::AlignTop,
				   QString(QChar(0x201C)));
		} else {
			const double left = std::min(g.area.right() - 12 * k - markW, placed.right() - 10 * k);
			p.drawText(QRectF(left, top, markW, markH), Qt::AlignRight | Qt::AlignTop,
				   QString(QChar(0x201D)));
		}
		drawCaption(p, g.caption, r.caption, 32 * k, accent, horizontal(s.align), k, bare);
		break;
	}
	case Layout::Strips: {
		drawStrips(p, g, s, text, r.caption, r.picture, k);
		break;
	}
	case Layout::Ribbon: {
		QPainterPath shape;
		shape.addRect(g.area);
		paintFill(p, g.area, shape, s, r.picture);
		if (!bare) {
			p.fillRect(QRectF(0, g.area.top(), W, 3 * k), lighter(rgb(s.color3)));
			drawSwooshes(p, g.area, W, k, accent, rgb(s.color3));
		}
		const QString caps = text.toUpper();
		const QFont f = fitFont(caps, g.text, g.maxPx, g.minPx, g.weight, int(Align::Centre), 108);
		drawText(p, g.text, caps, f, textColour, k, bare, int(Align::Centre));
		break;
	}
	case Layout::Laurel: {
		QPainterPath shape;
		shape.addRect(g.area);
		paintFill(p, g.area, shape, s, r.picture);
		if (!bare)
			drawBokeh(p, g.area, k, rgb(s.color2), accent);
		const QString caps = text.toUpper();
		const QFont f = fitFont(caps, g.text, g.maxPx, g.minPx, g.weight, int(Align::Centre), 108);
		const QRectF placed = drawText(p, g.text, caps, f, textColour, k, bare, int(Align::Centre));
		const double leaf = g.area.height() * 0.62;
		const double baseY = g.area.center().y() + leaf * 0.48;
		QColor laurel = textColour;
		laurel.setAlpha(235);
		drawLaurel(p, QPointF(placed.left() - 26 * k, baseY), leaf, false, laurel);
		drawLaurel(p, QPointF(placed.right() + 26 * k, baseY), leaf, true, laurel);
		break;
	}
	case Layout::TabBar:
		drawTabBar(p, g, s, text, words, r.caption, r.picture, k);
		break;
	case Layout::CutBar:
		drawCutBar(p, g, s, text, words, r.picture, k);
		break;
	case Layout::Notch:
		drawNotch(p, g, s, text, words, r.picture, k);
		break;
	case Layout::SidePanel:
		drawSidePanel(p, g, s, text, words, r.caption, r.picture, k);
		break;
	case Layout::SideFade:
		drawSideFade(p, g, s, text, words, r.caption, W, H, k);
		break;
	case Layout::TopReference:
		drawTopReference(p, g, s, text, words, r.caption, W, H, k);
		break;
	case Layout::LowerThird:
	default: {
		// The band runs to the bottom of the frame: the gradient fills the lower edge of the screen instead
		// of stopping short of it, and the words stay where they were, balanced above that edge.
		const QRectF band(g.area.left(), g.area.top(), g.area.width(), H - g.area.top());
		// With a line, the band's colour already rises out of the video above it and is solid by the time it
		// reaches the line, so the line sits inside the fade instead of being the edge of a hard box. With no
		// line the band's own top melts away instead.
		const bool line = !bare && s.line != int(AccentLine::None);
		if (line) {
			const double rise = 0.10 * H;
			const QRectF tall = band.adjusted(0, -rise, 0, 0);
			paintFill(p, tall, QPainterPath(), s, r.picture, rise / tall.height());
		} else {
			paintFill(p, band, QPainterPath(), s, r.picture);
		}
		if (!bare)
			drawAccent(p, QRectF(0, g.area.top(), W, 5 * k), s.line, accent);
		drawText(p, g.text, text, words, textColour, k, bare, s.align);
		drawCaption(p, g.caption, r.caption, 32 * k, accent, captionAlign(s.align), k, bare);
		break;
	}
	}
	return image;
}

QRect accentLineRect(const SlideStyle &s, int W, int H)
{
	if (s.line != int(AccentLine::Sweep))
		return QRect(); // only the Sweep gets its own moving layer
	const double k = H / 1080.0;
	switch (Layout(s.layout)) {
	case Layout::LowerThird:
		return QRect(0, int(std::lround(H * 0.70)), W, std::max(1, int(std::lround(5 * k))));
	case Layout::Rule: {
		const double w = W * 0.64, h = H * 0.29;
		const double x = s.align == int(Align::Right)    ? W - W * 0.06 - w
				 : s.align == int(Align::Centre) ? (W - w) / 2.0
								 : W * 0.06;
		if (s.align == int(Align::Right))
			return QRect(int(std::lround(x + w - 10 * k)), int(std::lround(H * 0.64)),
				     std::max(1, int(std::lround(10 * k))), int(std::lround(h)));
		if (s.align == int(Align::Centre))
			return QRect(int(std::lround(x)), int(std::lround(H * 0.64)), int(std::lround(w)),
				     std::max(1, int(std::lround(8 * k))));
		return QRect(int(std::lround(x)), int(std::lround(H * 0.64)), std::max(1, int(std::lround(10 * k))),
			     int(std::lround(h)));
	}
	default:
		return QRect(); // the other layouts have no plain line to sweep over
	}
}

QImage renderAccentLine(const SlideStyle &s, double seconds, const QSize &size, double opacity)
{
	QImage image(size.width(), size.height(), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	if (image.isNull() || opacity <= 0.0)
		return QImage();
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setOpacity(std::clamp(opacity, 0.0, 1.0));
	// The base: the same gradient the still frame has, so the sweep rides on what is already there.
	const QColor accent = rgb(s.accent);
	const bool horizontal = size.width() >= size.height();
	QLinearGradient base = horizontal ? QLinearGradient(0, 0, size.width(), 0)
					  : QLinearGradient(0, 0, 0, size.height());
	accentStops(base, accent);
	p.fillRect(image.rect(), base);
	// The light: a wide soft band that travels down the line and eases back — its tails smooth instead of
	// wedge-shaped, so it reads as a quiet shine, never a chase or a hard flash.
	const double span = horizontal ? size.width() : size.height();
	const double band = span * 0.5;
	const double cycle = std::fmod(seconds / 4.5, 2.0);
	const double t = cycle < 1.0 ? easeInOut(cycle) : easeInOut(2.0 - cycle);
	const double head = t * (span + band * 2.0) - band;
	QLinearGradient sheen = horizontal ? QLinearGradient(head - band, 0, head + band, 0)
					   : QLinearGradient(0, head - band, 0, head + band);
	QColor light = lighter(accent).lighter(150);
	light.setAlpha(160);
	auto soft = [&light](int a) {
		QColor c = light;
		c.setAlpha(a);
		return c;
	};
	const int full = light.alpha();
	sheen.setColorAt(0.00, soft(0));
	sheen.setColorAt(0.16, soft(int(full * 0.18)));
	sheen.setColorAt(0.34, soft(int(full * 0.55)));
	sheen.setColorAt(0.45, soft(int(full * 0.88)));
	sheen.setColorAt(0.50, soft(full));
	sheen.setColorAt(0.55, soft(int(full * 0.88)));
	sheen.setColorAt(0.66, soft(int(full * 0.55)));
	sheen.setColorAt(0.84, soft(int(full * 0.18)));
	sheen.setColorAt(1.00, soft(0));
	p.fillRect(image.rect(), sheen);
	return image.convertToFormat(QImage::Format_RGBA8888);
}

} // namespace laycue::slides
