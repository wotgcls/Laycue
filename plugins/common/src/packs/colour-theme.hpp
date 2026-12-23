// Colour themes: one click turns everything blue, dark, red... The design stays; only its colours change, and the words
// stay as easy to read as they were. Also makes up a new look at random. Pure C++17.
#pragma once

#include "packs/theme-pack.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace laycue::packs {

struct ColourTheme {
	std::string id;
	uint32_t mid = 0;    // the bar, behind light words (0xRRGGBB)
	uint32_t deep = 0;   // where the bar's colour runs to
	uint32_t accent = 0; // lines, tabs and the reference
	uint32_t pale = 0;   // the bar, behind dark words
};

const std::vector<ColourTheme> &colourThemes();
// A theme as text, and back, so it can travel with a pack to Laycue Titles, which knows its own designs.
std::string themeToText(const ColourTheme &theme);
bool themeFromText(const std::string &text, ColourTheme &out);
constexpr const char *kTint = "tint"; // the key it travels under, in ThemePack::title

// How light a colour looks (0..1), and how well two colours can be told apart (1..21; words need 4.5).
double luminance(uint32_t colour);
double contrast(uint32_t a, uint32_t b);
// The hue of `hue` at the lightness of `like`: what stood out against its neighbours still does.
uint32_t tinted(uint32_t like, uint32_t hue);

slides::SlideStyle recolour(const slides::SlideStyle &style, const ColourTheme &theme);
ClockLook recolour(const ClockLook &look, const ColourTheme &theme);
ThemePack recolour(const ThemePack &pack, const ColourTheme &theme);

// The colours, background and typeface of one look carried over to everything else, each keeping its own shape.
ThemePack spread(const slides::SlideStyle &look, const ThemePack &now);

// A new look: colours, shapes, typeface, texture. The same seed gives the same look. Keeps what the operator set for
// reading (size, capitals, full screen, logo).
ThemePack randomPack(uint32_t seed, const ThemePack &now);

} // namespace laycue::packs
