#include "check.hpp"
#include "core/deck.hpp"
#include "core/graphic-place.hpp"

#include <algorithm>

using namespace laycue::present;

namespace {

void put(std::vector<uint8_t> &out, uint32_t value, int bytes)
{
	for (int i = 0; i < bytes; ++i)
		out.push_back(uint8_t(value >> (8 * i)));
}

// Only the table of contents of a zip: all that is read.
std::vector<uint8_t> zipOf(const std::vector<std::string> &names)
{
	std::vector<uint8_t> out(10, 0);
	const uint32_t start = uint32_t(out.size());
	for (const std::string &n : names) {
		put(out, 0x02014b50, 4);
		for (int i = 0; i < 24; ++i)
			out.push_back(0);
		put(out, uint32_t(n.size()), 2);
		for (int i = 0; i < 16; ++i)
			out.push_back(0);
		out.insert(out.end(), n.begin(), n.end());
	}
	const uint32_t size = uint32_t(out.size()) - start;
	put(out, 0x06054b50, 4);
	put(out, 0, 4);
	put(out, uint32_t(names.size()), 2);
	put(out, uint32_t(names.size()), 2);
	put(out, size, 4);
	put(out, start, 4);
	put(out, 0, 2);
	return out;
}

} // namespace

TEST_CASE("slides: files are known by their ending")
{
	CHECK(kindOf("Sunday Sermon.PPTX") == FileKind::Presentation);
	CHECK(kindOf("a.b.jpeg") == FileKind::Picture);
	CHECK(kindOf("notes.docx") == FileKind::Other);
	CHECK(kindOf("pptx") == FileKind::Other);
}

TEST_CASE("slides: counts the slides in a PowerPoint file, and nothing in a broken one")
{
	const std::vector<uint8_t> zip = zipOf({"[Content_Types].xml", "ppt/slides/slide1.xml", "ppt/slides/slide2.xml",
						"ppt/slides/slide10.xml", "ppt/slides/_rels/slide1.xml.rels",
						"ppt/slideLayouts/slideLayout1.xml", "ppt/slides/slideX.xml"});
	CHECK(slidesInPptx(zip) == 3);
	CHECK(slidesInPptx({}) == 0);
	CHECK(slidesInPptx(std::vector<uint8_t>(100, 7)) == 0);
	// Cut short anywhere, it must not read past the end.
	for (size_t cut = 0; cut < zip.size(); ++cut)
		CHECK(slidesInPptx(std::vector<uint8_t>(zip.begin() + long(cut), zip.end())) <= 3);
}

TEST_CASE("slides: pictures sort the way people count")
{
	std::vector<std::string> names = {"Slide10.png", "slide2.png", "Slide1.png", "Slide02b.png"};
	std::sort(names.begin(), names.end(), naturalLess);
	CHECK(names == std::vector<std::string>({"Slide1.png", "slide2.png", "Slide02b.png", "Slide10.png"}));
	CHECK(!naturalLess("a", "a"));
}

TEST_CASE("slides: stepping stops at both ends")
{
	CHECK(stepSlide(0, 4, 1) == 1);
	CHECK(stepSlide(3, 4, 1) == 3);
	CHECK(stepSlide(0, 4, -1) == 0);
	CHECK(stepSlide(-1, 4, 1) == 0);
	CHECK(stepSlide(0, 0, 1) == -1);
}

TEST_CASE("slides: each set gets a safe folder of its own")
{
	CHECK(deckId("Sunday Sermon!", {}) == "sunday-sermon");
	CHECK(deckId("../../etc", {}) == "etc");
	CHECK(deckId("Sunday Sermon", {"sunday-sermon"}) == "sunday-sermon-2");
	CHECK(deckId("主日", {}) == "slides");
}

TEST_CASE("graphics: a logo stays inside its corner, a theme covers the screen")
{
	const GraphicBox full = graphicBox(int(Place::FullFrame), 1, 1920, 1080);
	CHECK(full.x == 0 && full.y == 0 && full.width == 1920 && full.height == 1080);
	for (int place = int(Place::TopLeft); place < int(Place::Count); ++place) {
		for (int size = 0; size < int(GraphicSize::Count); ++size) {
			const GraphicBox b = graphicBox(place, size, 1280, 720);
			CHECK(b.x > 0 && b.y > 0 && b.x + b.width < 1280 && b.y + b.height < 720);
		}
	}
	CHECK(graphicBox(int(Place::BottomRight), 1, 1920, 1080).x > 960);
	CHECK(graphicBox(99, 1, 1920, 1080).width == 1920);
}

TEST_CASE("graphics: only a big picture the shape of the screen covers it")
{
	CHECK(looksFullScreen(1920, 1080));
	CHECK(!looksFullScreen(400, 400));
	CHECK(!looksFullScreen(320, 180));
	CHECK(!looksFullScreen(-1, -1));
}
