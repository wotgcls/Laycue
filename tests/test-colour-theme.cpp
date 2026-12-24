#include "check.hpp"

#include "core/recolour.hpp"
#include "motion/life.hpp"
#include "packs/colour-theme.hpp"

#include <algorithm>
#include <cmath>
#include <set>

using namespace laycue::packs;
using laycue::slides::Fill;
using laycue::slides::SlideStyle;

namespace {
bool wordsRead(const SlideStyle &s)
{
	if (s.fill != int(Fill::Solid) && s.fill != int(Fill::Gradient))
		return true; // no bar of its own colours behind the words
	return contrast(s.text, s.color1) >= 4.5 && contrast(s.text, s.color2) >= 4.5;
}
} // namespace

TEST_CASE("colour themes: words stay readable on every pack in every theme")
{
	CHECK(colourThemes().size() >= 8);
	for (const ColourTheme &t : colourThemes()) {
		for (const ThemePack &pack : builtInPacks()) {
			const ThemePack p = recolour(pack, t);
			CHECK(wordsRead(p.lyrics));
			CHECK(wordsRead(p.scripture));
			CHECK(contrast(p.clock.text, p.clock.panel) >= 4.5);
			CHECK_EQ(p.lyrics.layout, pack.lyrics.layout); // only the colours change
			CHECK_EQ(p.scripture.font, pack.scripture.font);
			CHECK_EQ(p.clock.design, pack.clock.design);
		}
		ColourTheme back;
		CHECK(themeFromText(themeToText(t), back));
		CHECK(back.mid == t.mid && back.deep == t.deep && back.accent == t.accent && back.pale == t.pale);
	}
	ColourTheme none;
	CHECK(!themeFromText("blue", none));
	CHECK(!themeFromText("", none));
}

TEST_CASE("colour themes: a tinted colour is as light as the one it replaces")
{
	for (uint32_t like : {0x000000u, 0xFFFFFFu, 0xF2B01Eu, 0xC4121Eu, 0x2E8BFFu, 0x808080u})
		for (const ColourTheme &t : colourThemes())
			CHECK(std::fabs(luminance(tinted(like, t.accent)) - luminance(like)) < 0.02);
}

TEST_CASE("random look: always complete and readable, and really different")
{
	std::set<std::string> looks;
	ThemePack now = builtInPacks().front();
	now.scripture.sizePercent = 120;
	now.lyrics.layout = int(laycue::slides::Layout::FullScreen);
	for (uint32_t seed = 0; seed < 500; ++seed) {
		const ThemePack p = randomPack(seed, now);
		ThemePack copy = p;
		CHECK(sanitize(copy));
		CHECK(copy.lyrics == p.lyrics && copy.scripture == p.scripture && copy.clock == p.clock);
		CHECK(wordsRead(p.lyrics) && wordsRead(p.scripture));
		CHECK(contrast(p.clock.text, p.clock.panel) >= 4.5);
		CHECK_EQ(p.scripture.sizePercent, 120); // what was set for reading stays
		CHECK_EQ(p.lyrics.layout, now.lyrics.layout);
		CHECK(p.scripture == randomPack(seed, now).scripture);
		looks.insert(p.title.at("base") + p.title.at(kTint) + std::to_string(p.scripture.layout));
	}
	CHECK(looks.size() > 200);
}

TEST_CASE("spread: one look's colours reach everything, each keeping its own shape")
{
	for (const ThemePack &from : builtInPacks()) {
		const ThemePack now = builtInPacks().back();
		const ThemePack p = spread(from.scripture, now);
		CHECK_EQ(p.lyrics.layout, now.lyrics.layout);
		CHECK_EQ(p.lyrics.color1, from.scripture.color1);
		CHECK_EQ(p.lyrics.text, from.scripture.text);
		CHECK_EQ(p.clock.design, now.clock.design);
		CHECK(contrast(p.clock.text, p.clock.panel) >= 4.5);
		ColourTheme t;
		CHECK(themeFromText(p.title.at(kTint), t));
		CHECK(contrast(0xFFFFFF, t.mid) >= 4.5);
	}
}

TEST_CASE("colour themes: every name design keeps its shapes and reads as well as before")
{
	using namespace laycue::titles;
	const auto number = [](const Rgba &c) {
		return (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | uint32_t(c.b);
	};
	for (const TitleTemplate &design : builtInTemplates()) {
		for (const ColourTheme &t : colourThemes()) {
			const Palette was = design.palette, now = recolour(was, t);
			CHECK_EQ(int(now.panel.a), int(was.panel.a)); // a design without a bar gets none
			CHECK_EQ(int(now.accent.a), int(was.accent.a));
			if (was.panel.a > 128) {
				const double before = std::min(4.5, contrast(number(was.text), number(was.panel)));
				CHECK(contrast(number(now.text), number(now.panel)) >= before - 0.01);
			}
		}
	}
}

TEST_CASE("movement: every kind keeps its name, and the textures choose their own")
{
	using namespace laycue;
	for (int i = 0; i < motion::kLifeCount; ++i) {
		motion::Life back = motion::Life::Auto;
		CHECK(motion::lifeFromName(motion::lifeName(motion::Life(i)), back));
		CHECK_EQ(int(back), i);
	}
	slides::SlideStyle s;
	CHECK(slides::lifeOf(s) == motion::Life::Blinds); // a bar
	s.layout = int(slides::Layout::FullScreen);
	CHECK(slides::lifeOf(s) == motion::Life::Off);
	s.texture = int(slides::Texture::Snow);
	CHECK(slides::lifeOf(s) == motion::Life::Snow);
	s.life = int(motion::Life::Off); // "Still" wins over the texture
	CHECK(slides::lifeOf(s) == motion::Life::Off);
}
