#include "core/layouts.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace laycue {

const std::vector<LayoutTemplate> &layoutTemplates()
{
	static const std::vector<LayoutTemplate> all = {
		{"full", "Laycue.Layout.Full", "Laycue.Layout.FullHint", {{0, 0, 1, 1, "Laycue.Slot.Main"}}},
		{"speaker-and-slides",
		 "Laycue.Layout.SpeakerSlides",
		 "Laycue.Layout.SpeakerSlidesHint",
		 {{0, 0, 1.0 / 3.0, 1, "Laycue.Slot.Speaker"}, {1.0 / 3.0, 0, 2.0 / 3.0, 1, "Laycue.Slot.Slides"}}},
		{"side-by-side",
		 "Laycue.Layout.SideBySide",
		 "Laycue.Layout.SideBySideHint",
		 {{0, 0, 0.5, 1, "Laycue.Slot.Left"}, {0.5, 0, 0.5, 1, "Laycue.Slot.Right"}}},
		{"main-and-side",
		 "Laycue.Layout.MainAndSide",
		 "Laycue.Layout.MainAndSideHint",
		 {{0, 0, 2.0 / 3.0, 1, "Laycue.Slot.Main"}, {2.0 / 3.0, 0, 1.0 / 3.0, 1, "Laycue.Slot.Side"}}},
		{"picture-in-picture",
		 "Laycue.Layout.Pip",
		 "Laycue.Layout.PipHint",
		 {{0, 0, 1, 1, "Laycue.Slot.Main"}, {0.68, 0.66, 0.30, 0.30, "Laycue.Slot.Small"}}},
		{"stacked",
		 "Laycue.Layout.Stacked",
		 "Laycue.Layout.StackedHint",
		 {{0, 0, 1, 0.5, "Laycue.Slot.Top"}, {0, 0.5, 1, 0.5, "Laycue.Slot.Bottom"}}},
		{"four-grid",
		 "Laycue.Layout.Grid",
		 "Laycue.Layout.GridHint",
		 {{0, 0, 0.5, 0.5, "Laycue.Slot.One"},
		  {0.5, 0, 0.5, 0.5, "Laycue.Slot.Two"},
		  {0, 0.5, 0.5, 0.5, "Laycue.Slot.Three"},
		  {0.5, 0.5, 0.5, 0.5, "Laycue.Slot.Four"}}},
	};
	return all;
}

const LayoutTemplate *findTemplate(const std::string &id)
{
	for (const LayoutTemplate &layout : layoutTemplates()) {
		if (id == layout.id)
			return &layout;
	}
	return nullptr;
}

namespace {
// Two parts that share the canvas along one axis: the second starts where the first ends.
bool splitsHorizontally(const LayoutTemplate &t)
{
	return t.shapes.size() == 2 && t.shapes[0].h > 0.9999 && t.shapes[1].h > 0.9999 && t.shapes[0].x < 0.0001 &&
	       t.shapes[0].w + t.shapes[1].w > 0.9999 && t.shapes[1].x + t.shapes[1].w > 0.9999 &&
	       t.shapes[1].x > 0.0001;
}
bool splitsVertically(const LayoutTemplate &t)
{
	return t.shapes.size() == 2 && t.shapes[0].w > 0.9999 && t.shapes[1].w > 0.9999 && t.shapes[0].y < 0.0001 &&
	       t.shapes[0].h + t.shapes[1].h > 0.9999 && t.shapes[1].y + t.shapes[1].h > 0.9999 &&
	       t.shapes[1].y > 0.0001;
}
} // namespace

bool hasSplit(const LayoutTemplate &layout)
{
	return splitsHorizontally(layout) || splitsVertically(layout);
}

int defaultSplit(const LayoutTemplate &layout)
{
	if (splitsHorizontally(layout))
		return int(layout.shapes[0].w * 100.0 + 0.5);
	if (splitsVertically(layout))
		return int(layout.shapes[0].h * 100.0 + 0.5);
	return 0;
}

LayoutTemplate withSplit(const LayoutTemplate &layout, int split)
{
	if (split <= 0 || !hasSplit(layout))
		return layout;
	const double first = std::min(kMaxSplit, std::max(kMinSplit, split)) / 100.0;
	LayoutTemplate out = layout;
	if (splitsHorizontally(layout)) {
		out.shapes[0].w = first;
		out.shapes[1].x = first;
		out.shapes[1].w = 1.0 - first;
	} else {
		out.shapes[0].h = first;
		out.shapes[1].y = first;
		out.shapes[1].h = 1.0 - first;
	}
	return out;
}

bool canFollow(const LayoutTemplate &layout, int slot)
{
	if (slot < 0 || slot >= int(layout.shapes.size()))
		return false;
	const SlotShape &s = layout.shapes[size_t(slot)];
	return s.h > 0 && s.w / s.h < 0.9 && std::string(s.nameKey) != "Laycue.Slot.Slides";
}

std::vector<RectF> slotRects(const LayoutTemplate &layout, double canvasWidth, double canvasHeight, double gap)
{
	std::vector<RectF> rects;
	if (canvasWidth <= 0 || canvasHeight <= 0)
		return rects;
	gap = std::max(0.0, std::min(gap, std::min(canvasWidth, canvasHeight) / 8.0));
	const double half = gap / 2.0;
	for (const SlotShape &slot : layout.shapes) {
		RectF r{slot.x * canvasWidth, slot.y * canvasHeight, slot.w * canvasWidth, slot.h * canvasHeight};
		// Shrink each side by half a gap where it touches another slot, a full gap at the canvas edge
		// for the outer border; simply inset every slot by `half` and add `half` at the canvas edge.
		const double left = slot.x <= 0.0001 ? gap : half;
		const double top = slot.y <= 0.0001 ? gap : half;
		const double right = slot.x + slot.w >= 0.9999 ? gap : half;
		const double bottom = slot.y + slot.h >= 0.9999 ? gap : half;
		r.x += left;
		r.y += top;
		r.w -= left + right;
		r.h -= top + bottom;
		rects.push_back(r);
	}
	return rects;
}

namespace {

double shapeOf(const PartSize &size)
{
	return size.w > 0 && size.h > 0 ? size.w / size.h : 16.0 / 9.0;
}

// Two parts in a row, in `area`: the row is as tall as its picture shown whole, and always as wide as the area.
std::vector<RectF> arrangeRow(const LayoutTemplate &layout, const RectF &area, double gap, const Room &room,
			      const std::vector<PartSize> &sizes)
{
	const double wide = area.w - gap;
	double w[2] = {wide * layout.shapes[0].w, wide * layout.shapes[1].w};
	double h[2] = {area.h, area.h};
	const bool whole[2] = {sizes[0].whole, sizes[1].whole};
	for (int i = 0; i < 2; ++i) {
		if (whole[i])
			h[i] = w[i] / shapeOf(sizes[size_t(i)]);
	}
	if (whole[0] != whole[1]) {
		// The whole picture decides the height; the other part takes that height and the width that is left.
		const int fixed = whole[0] ? 0 : 1;
		h[fixed] = std::min(h[fixed], area.h);
		w[fixed] = h[fixed] * shapeOf(sizes[size_t(fixed)]);
		w[1 - fixed] = wide - w[fixed];
		h[1 - fixed] = h[fixed];
	} else if (whole[0]) {
		const double most = std::max(h[0], h[1]);
		const double scale = most > area.h ? area.h / most : 1.0;
		for (int i = 0; i < 2; ++i) {
			w[i] *= scale;
			h[i] *= scale;
		}
	}
	const double x = area.x + (area.w - w[0] - w[1] - gap) / 2.0, middle = area.y + area.h / 2.0;
	std::vector<RectF> parts = {{x, middle - h[0] / 2.0, w[0], h[0]},
				    {x + w[0] + gap, middle - h[1] / 2.0, w[1], h[1]}};
	// A part that fills and is not under what is at the top goes all the way up, if that is worth it.
	for (size_t i = 0; i < 2 && room.topTo > room.topFrom; ++i) {
		RectF &p = parts[i];
		const bool under = p.x < room.topTo + gap && room.topFrom - gap < p.right();
		if (!whole[i] && !under && p.y - gap > p.h * 0.2) {
			p.h = p.bottom() - gap;
			p.y = gap;
		}
	}
	return parts;
}

RectF inside(const PartSize &size, const RectF &box)
{
	return size.whole ? fitInsideWindow(shapeOf(size) * 1000.0, 1000.0, box).box : box;
}

} // namespace

std::vector<RectF> arrangeParts(const LayoutTemplate &layout, double canvasWidth, double canvasHeight, double gap,
				const Room &room, const std::vector<PartSize> &given)
{
	if (canvasWidth <= 0 || canvasHeight <= 0)
		return {};
	std::vector<PartSize> sizes = given;
	sizes.resize(layout.shapes.size());
	gap = std::max(0.0, std::min(gap, std::min(canvasWidth, canvasHeight) / 8.0));
	const double top = std::max(gap, std::min(room.top, canvasHeight * 0.4));
	const double bottom = std::max(gap, std::min(room.bottom, canvasHeight * 0.4));
	const RectF area{gap, top, canvasWidth - 2 * gap, canvasHeight - top - bottom};
	if (splitsHorizontally(layout))
		return arrangeRow(layout, area, gap, room, sizes);

	std::vector<RectF> parts;
	if (std::string(layout.id) == "picture-in-picture") {
		const RectF main = inside(sizes[0], area);
		const double w = main.w * layout.shapes[1].w, h = w * canvasHeight / canvasWidth;
		RectF corner = inside(sizes[1], {0, 0, w, h});
		corner.x = main.right() - gap - corner.w;
		corner.y = main.bottom() - gap - corner.h;
		return {main, corner};
	}
	// Cells of the area. Pictures shown whole are drawn together, so the space between them is the same everywhere.
	double cellW = 0, cellH = 0;
	int columns = 1, rows = 1;
	for (size_t i = 0; i < layout.shapes.size(); ++i) {
		const SlotShape &s = layout.shapes[i];
		columns = std::max(columns, int(1.0 / std::max(0.01, s.w) + 0.5));
		rows = s.w > 0.9999 && layout.shapes.size() > 1 ? int(layout.shapes.size())
								: std::max(rows, int(1.0 / std::max(0.01, s.h) + 0.5));
	}
	const double wide = area.w - (columns - 1) * gap, tall = area.h - (rows - 1) * gap;
	for (size_t i = 0; i < layout.shapes.size(); ++i) {
		const RectF box = inside(sizes[i], {0, 0, wide * layout.shapes[i].w, tall * layout.shapes[i].h});
		parts.push_back(box);
		cellW = std::max(cellW, box.w);
		cellH += box.h;
	}
	if (columns == 1) { // one above the other, or a single part
		double y = area.y + (area.h - cellH - (rows - 1) * gap) / 2.0;
		for (RectF &p : parts) {
			p.x = area.x + (area.w - p.w) / 2.0;
			p.y = y;
			y += p.h + gap;
		}
		return parts;
	}
	cellH = 0;
	for (const RectF &p : parts)
		cellH = std::max(cellH, p.h);
	const double left = area.x + (area.w - columns * cellW - (columns - 1) * gap) / 2.0;
	const double up = area.y + (area.h - rows * cellH - (rows - 1) * gap) / 2.0;
	for (size_t i = 0; i < parts.size(); ++i) {
		const int column = int(layout.shapes[i].x * columns + 0.5), row = int(layout.shapes[i].y * rows + 0.5);
		parts[i].x = left + column * (cellW + gap) + (cellW - parts[i].w) / 2.0;
		parts[i].y = up + row * (cellH + gap) + (cellH - parts[i].h) / 2.0;
	}
	return parts;
}

Room topRoomFor(const std::vector<RectF> &spots, double canvasHeight, double gap)
{
	Room room;
	for (const RectF &spot : spots) {
		if (spot.empty() || spot.y >= canvasHeight * 0.15 || spot.bottom() > canvasHeight * kMostTopRoom)
			continue;
		const bool first = room.top <= 0;
		room.top = std::max(room.top, std::ceil((spot.bottom() + gap * 0.6) / 8.0) * 8.0);
		room.topFrom = first ? spot.x : std::min(room.topFrom, spot.x);
		room.topTo = first ? spot.right() : std::max(room.topTo, spot.right());
	}
	return room;
}

int partForWords(const LayoutTemplate &layout, int follow)
{
	if (layout.shapes.size() != 2 || std::string(layout.id) == "picture-in-picture")
		return -1;
	return follow == 1 ? 0 : 1;
}

} // namespace laycue
