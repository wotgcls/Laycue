// Layout templates: split screen, picture in picture and so on. A template is a list of slots,
// each a share of the canvas; Laycue puts one source in each slot. Pure logic: no libobs, no Qt.
#pragma once

#include "core/geometry.hpp"

#include <string>
#include <vector>

namespace laycue {

// A slot as fractions of the canvas (0..1).
struct SlotShape {
	double x = 0;
	double y = 0;
	double w = 1;
	double h = 1;
	const char *nameKey = ""; // locale key for the slot's label, e.g. "Laycue.Slot.Main"
};

struct LayoutTemplate {
	const char *id;      // saved in the config, never changes
	const char *nameKey; // locale key
	const char *hintKey; // locale key: when to use it
	std::vector<SlotShape> shapes;
};

// All built-in templates, in the order they are offered.
const std::vector<LayoutTemplate> &layoutTemplates();

// The template with this id, or null.
const LayoutTemplate *findTemplate(const std::string &id);

// Split screens (two parts side by side or one above the other) can have the first part wider or taller.
// `split` is the first part's share in percent. 0 means the template's own proportion.
constexpr int kMinSplit = 20;
constexpr int kMaxSplit = 80;
constexpr int kSplitStep = 5;
bool hasSplit(const LayoutTemplate &layout);
int defaultSplit(const LayoutTemplate &layout); // the template's own first-part share, in percent (0 if none)
// The template with its first part given `split` percent (clamped to kMinSplit..kMaxSplit). A template
// that can't be split, or split == 0, comes back unchanged.
LayoutTemplate withSplit(const LayoutTemplate &layout, int split);

// Whether this part is narrow enough to trim a camera's sides, so there is something to follow a speaker with.
bool canFollow(const LayoutTemplate &layout, int slot);

// Each slot's rectangle on a canvas. `gap` is the space left between slots and around the edge
// (canvas pixels); slots never overlap unless the template says so (picture in picture).
std::vector<RectF> slotRects(const LayoutTemplate &layout, double canvasWidth, double canvasHeight, double gap);

// The size of what goes in a part, and whether all of it must show (else it fills the part and is trimmed).
struct PartSize {
	double w = 0;
	double h = 0;
	bool whole = false;
};

// Room kept free of parts: at the top for a logo or a timer, at the bottom for verses, songs and names.
struct Room {
	double top = 0;
	double bottom = 0;
	double topFrom = 0; // the stretch of the top that is taken, left to right; 0..0 is all of it
	double topTo = 0;
};
constexpr double kWordsRoom = 0.345; // share of the canvas height that a two-line verse with its tab needs
constexpr double kMostTopRoom = 0.25;

// Where each part goes in a layout with a background: `gap` around and between them, clear of `room`. Parts side by
// side run from edge to edge and share one top and one bottom line; a part shown whole gets exactly its picture's shape.
// A speaker who is not under the logo keeps the full height.
std::vector<RectF> arrangeParts(const LayoutTemplate &layout, double canvasWidth, double canvasHeight, double gap,
				const Room &room, const std::vector<PartSize> &sizes);

// The room that the things in the top of the picture need (a logo, a timer): `spots` are their rectangles. No room if
// there is nothing there. In steps of 8 px, so a small change does not move everything.
Room topRoomFor(const std::vector<RectF> &spots, double canvasHeight, double gap);

// The part of a two-part split where verses and songs go by default: beside the speaker, never over them. -1 when the
// shape has no such part (one picture, a small picture in a corner, a grid).
int partForWords(const LayoutTemplate &layout, int follow);

} // namespace laycue
