#include "check.hpp"

#include "core/layouts.hpp"

using laycue::RectF;

#include <algorithm>
#include <cmath>
#include <string>
#define CHECK_NEAR(a, b, e) CHECK(std::fabs((a) - (b)) < (e))

TEST_CASE("layouts: every template has slots and a known id")
{
	CHECK(!laycue::layoutTemplates().empty());
	for (const auto &layout : laycue::layoutTemplates()) {
		CHECK(!layout.shapes.empty());
		CHECK(laycue::findTemplate(layout.id) == &layout);
	}
	CHECK(laycue::findTemplate("nope") == nullptr);
}

TEST_CASE("layouts: side by side splits the canvas in two with no gap")
{
	const auto *layout = laycue::findTemplate("side-by-side");
	const auto rects = laycue::slotRects(*layout, 1920, 1080, 0);
	CHECK_EQ(int(rects.size()), 2);
	CHECK_EQ(int(rects[0].w), 960);
	CHECK_EQ(int(rects[1].x), 960);
	CHECK_EQ(int(rects[1].h), 1080);
}

TEST_CASE("layouts: a gap keeps slots apart and inside the canvas")
{
	const auto *layout = laycue::findTemplate("four-grid");
	const auto rects = laycue::slotRects(*layout, 1920, 1080, 24);
	CHECK_EQ(int(rects.size()), 4);
	for (const RectF &r : rects) {
		CHECK(r.x >= 24 - 0.001);
		CHECK(r.y >= 24 - 0.001);
		CHECK(r.right() <= 1920 - 24 + 0.001);
		CHECK(r.bottom() <= 1080 - 24 + 0.001);
	}
	CHECK(!laycue::overlapsMeaningfully(rects[0], rects[1]));
	CHECK(!laycue::overlapsMeaningfully(rects[0], rects[2]));
	CHECK(rects[1].x - rects[0].right() >= 24 - 0.001);
}

TEST_CASE("layouts: picture in picture keeps the small slot over the main one")
{
	const auto *layout = laycue::findTemplate("picture-in-picture");
	const auto rects = laycue::slotRects(*layout, 1920, 1080, 0);
	CHECK(rects[1].w < rects[0].w);
	CHECK(rects[1].right() <= 1920);
	CHECK(rects[1].bottom() <= 1080);
}

TEST_CASE("layouts: a huge gap is limited and an empty canvas gives nothing")
{
	const auto *layout = laycue::findTemplate("stacked");
	const auto rects = laycue::slotRects(*layout, 1920, 1080, 5000);
	for (const RectF &r : rects)
		CHECK(r.w > 0 && r.h > 0);
	CHECK(laycue::slotRects(*layout, 0, 0, 10).empty());
}

TEST_CASE("layouts: a two-part split can give the first part more or less room")
{
	using namespace laycue;
	const LayoutTemplate *side = findTemplate("side-by-side");
	const LayoutTemplate *big = findTemplate("main-and-side");
	const LayoutTemplate *stacked = findTemplate("stacked");
	CHECK(side && big && stacked);
	CHECK(hasSplit(*side) && hasSplit(*big) && hasSplit(*stacked));
	CHECK(!hasSplit(*findTemplate("four-grid")) && !hasSplit(*findTemplate("full")) &&
	      !hasSplit(*findTemplate("picture-in-picture")));
	CHECK_EQ(defaultSplit(*side), 50);
	CHECK_EQ(defaultSplit(*big), 67);

	const LayoutTemplate wide = withSplit(*side, 70);
	CHECK_NEAR(wide.shapes[0].w, 0.7, 1e-9);
	CHECK_NEAR(wide.shapes[1].x, 0.7, 1e-9);
	CHECK_NEAR(wide.shapes[1].w, 0.3, 1e-9);
	const std::vector<RectF> rects = slotRects(wide, 1920, 1080, 0);
	CHECK_NEAR(rects[0].w, 1344, 1e-6);
	CHECK_NEAR(rects[1].x, 1344, 1e-6);
	CHECK_NEAR(rects[0].w + rects[1].w, 1920, 1e-6); // nothing lost or doubled

	const LayoutTemplate tall = withSplit(*stacked, 30);
	CHECK_NEAR(tall.shapes[0].h, 0.3, 1e-9);
	CHECK_NEAR(tall.shapes[1].y, 0.3, 1e-9);

	CHECK_NEAR(withSplit(*side, 5).shapes[0].w, kMinSplit / 100.0, 1e-9);         // clamped
	CHECK_NEAR(withSplit(*side, 99).shapes[0].w, kMaxSplit / 100.0, 1e-9);        // clamped
	CHECK_NEAR(withSplit(*side, 0).shapes[0].w, 0.5, 1e-9);                       // 0 = the template's own
	CHECK_NEAR(withSplit(*findTemplate("four-grid"), 70).shapes[0].w, 0.5, 1e-9); // can't be split: unchanged
}

TEST_CASE("layouts: a speaker can be followed only in a part narrower than the camera")
{
	using namespace laycue;
	const auto *speaker = findTemplate("speaker-and-slides");
	CHECK(speaker != nullptr);
	CHECK(hasSplit(*speaker));
	CHECK(canFollow(*speaker, 0));
	CHECK(!canFollow(*speaker, 1)); // slides, never the speaker
	CHECK(!canFollow(*findTemplate("full"), 0));
	CHECK(canFollow(*findTemplate("side-by-side"), 1));
	CHECK(!canFollow(*speaker, -1));
	CHECK(!canFollow(*speaker, 9));
}

TEST_CASE("layouts: with a background the parts line up from edge to edge, clear of the words and the logo")
{
	using namespace laycue;
	const double W = 1920, H = 1080, gap = 39;
	const PartSize camera{1920, 1080, false}, slides{1920, 1080, true};
	const Room rooms[] = {{0, 0}, {0, H * kWordsRoom}, {248, H * kWordsRoom}};
	for (const Room &room : rooms) {
		for (int split : {0, 20, 40, 50, 65, 80}) {
			const LayoutTemplate shape = withSplit(*findTemplate("speaker-and-slides"), split);
			const std::vector<RectF> r = arrangeParts(shape, W, H, gap, room, {camera, slides});
			CHECK_EQ(int(r.size()), 2);
			CHECK_NEAR(r[0].x, gap, 0.01);           // from one edge...
			CHECK_NEAR(r[1].right(), W - gap, 0.01); // ...to the other
			CHECK_NEAR(r[1].x - r[0].right(), gap, 0.01);
			CHECK_NEAR(r[0].y, r[1].y, 0.01); // one top line, one bottom line
			CHECK_NEAR(r[0].h, r[1].h, 0.01);
			CHECK_NEAR(r[1].w / r[1].h, 16.0 / 9.0, 0.01); // the slides show whole
			CHECK(r[0].w > 100);
			CHECK(r[0].y >= std::max(gap, room.top) - 0.01);
			CHECK(r[0].bottom() <= H - std::max(gap, room.bottom) + 0.01);
		}
	}
	// Every other shape stays clear of the words too, and its parts never touch.
	for (const LayoutTemplate &shape : layoutTemplates()) {
		for (bool whole : {false, true}) {
			const PartSize size{1920, 1080, whole};
			const std::vector<RectF> r = arrangeParts(shape, W, H, gap, rooms[2], {size, size, size, size});
			CHECK_EQ(r.size(), shape.shapes.size());
			for (size_t i = 0; i < r.size(); ++i) {
				CHECK(r[i].w > 50 && r[i].h > 50);
				CHECK(r[i].x >= gap - 0.01 && r[i].right() <= W - gap + 0.01);
				CHECK(r[i].y >= 248 - 0.01 && r[i].bottom() <= H - H * kWordsRoom + 0.01);
				for (size_t k = 0; k < i && std::string(shape.id) != "picture-in-picture"; ++k)
					CHECK(intersect(r[i], r[k]).area() < 0.01);
			}
		}
	}
	CHECK(arrangeParts(*findTemplate("full"), 0, 0, gap, {}, {}).empty());
}

TEST_CASE("layouts: room at the top is only kept for something small that is there")
{
	using namespace laycue;
	CHECK_EQ(topRoomFor({}, 1080, 39).top, 0.0);
	CHECK_EQ(topRoomFor({{1670, 65, 160, 160}}, 1080, 39).top, 256.0); // a logo in the corner
	CHECK_EQ(topRoomFor({{0, 0, 1920, 1080}}, 1080, 39).top, 0.0);     // a full overlay is not a logo
	CHECK_EQ(topRoomFor({{700, 440, 500, 200}}, 1080, 39).top, 0.0);   // a timer in the middle
	CHECK_EQ(topRoomFor({{100, 900, 160, 100}}, 1080, 39).top, 0.0);   // a logo at the bottom
}

TEST_CASE("layouts: a speaker who is not under the logo keeps the full height")
{
	using namespace laycue;
	const LayoutTemplate &shape = *findTemplate("speaker-and-slides");
	const std::vector<PartSize> sizes = {{1920, 1080, false}, {1920, 1080, true}};
	Room room = topRoomFor({{1670, 65, 160, 160}}, 1080, 39); // top right, over the slides
	room.bottom = 1080 * kWordsRoom;
	std::vector<RectF> r = arrangeParts(shape, 1920, 1080, 39, room, sizes);
	CHECK_NEAR(r[0].y, 39, 0.01);
	CHECK_NEAR(r[0].bottom(), r[1].bottom(), 0.01); // the same line at the bottom
	CHECK(r[1].y >= 225);
	CHECK(r[0].w / r[0].h < 1.6); // narrower than the camera, so there is something to follow with
	room.topFrom = 60;            // a logo top left as well: both parts make way
	r = arrangeParts(shape, 1920, 1080, 39, room, sizes);
	CHECK_NEAR(r[0].y, r[1].y, 0.01);
}

TEST_CASE("layouts: verses go beside the speaker, not over them")
{
	using namespace laycue;
	CHECK_EQ(partForWords(*findTemplate("speaker-and-slides"), 0), 1);
	CHECK_EQ(partForWords(*findTemplate("side-by-side"), 1), 0);
	CHECK_EQ(partForWords(*findTemplate("side-by-side"), -1), 1);
	CHECK_EQ(partForWords(*findTemplate("full"), -1), -1);
	CHECK_EQ(partForWords(*findTemplate("picture-in-picture"), -1), -1);
	CHECK_EQ(partForWords(*findTemplate("four-grid"), -1), -1);
}
