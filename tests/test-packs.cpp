#include "check.hpp"

#include "core/title-templates.hpp"
#include "packs/theme-pack.hpp"

#include <set>

using namespace laycue::packs;

TEST_CASE("packs: every built-in pack is complete and already in range")
{
	std::set<std::string> ids, names;
	for (const ThemePack &pack : builtInPacks()) {
		ids.insert(pack.id);
		names.insert(pack.name);
		CHECK(!pack.note.empty());
		CHECK(findBuiltIn(pack.id) == &pack);
		CHECK_EQ(idFromName(pack.id), pack.id); // an id is safe as a file name
		ThemePack copy = pack;
		CHECK(sanitize(copy));
		CHECK(copy.lyrics == pack.lyrics);
		CHECK(copy.scripture == pack.scripture);
		CHECK(copy.clock == pack.clock);
		// Its name design exists in Laycue Titles and keeps the pack's colours.
		const laycue::titles::Overrides title = laycue::titles::fromMap(pack.title);
		CHECK(laycue::titles::findTemplate(title.baseId) != nullptr);
		// Built-in packs never point at files on somebody's computer.
		CHECK(pack.lyrics.picture.empty() && pack.scripture.picture.empty());
	}
	CHECK(ids.size() >= 10);
	CHECK_EQ(ids.size(), builtInPacks().size());
	CHECK_EQ(names.size(), builtInPacks().size());
	CHECK(findBuiltIn("christmas") != nullptr);
	CHECK(findBuiltIn("nope") == nullptr);
}

TEST_CASE("packs: names become safe ids")
{
	CHECK_EQ(idFromName("Easter Morning!"), std::string("easter-morning"));
	CHECK_EQ(idFromName("  ../../Etc  "), std::string("etc"));
	CHECK(!idFromName("").empty());
	CHECK(!idFromName("***").empty());
}

TEST_CASE("packs: a pack from a file is brought into range, and one without a name is refused")
{
	ThemePack pack = builtInPacks().front();
	pack.id = "../Bad Id";
	pack.name = std::string(500, 'n');
	pack.lyrics.layout = 900;
	pack.clock.text = 0xFFFFFFFF;
	CHECK(sanitize(pack));
	CHECK(pack.id.find('/') == std::string::npos);
	CHECK(pack.name.size() < 100);
	CHECK(pack.lyrics.layout < laycue::slides::kLayoutCount);
	CHECK(pack.clock.text <= 0xFFFFFF);
	pack.name.clear();
	CHECK(!sanitize(pack));
}
