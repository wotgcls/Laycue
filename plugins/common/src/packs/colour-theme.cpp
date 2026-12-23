#include "packs/colour-theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace laycue::packs {

using slides::Align;
using slides::Fill;
using slides::Font;
using slides::Layout;
using slides::SlideStyle;
using slides::Texture;

namespace {

double linear(uint32_t channel)
{
	const double c = double(channel) / 255.0;
	return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

uint32_t mix(uint32_t a, uint32_t b, double share)
{
	uint32_t out = 0;
	for (int shift : {16, 8, 0}) {
		const double from = double((a >> shift) & 255), to = double((b >> shift) & 255);
		out |= uint32_t(std::lround(from + (to - from) * share)) << shift;
	}
	return out;
}

bool isLight(uint32_t words)
{
	return luminance(words) > 0.35;
}

bool readable(uint32_t words, uint32_t behind, uint32_t behind2)
{
	return contrast(words, behind) >= 4.5 && contrast(words, behind2) >= 4.5;
}

} // namespace

const std::vector<ColourTheme> &colourThemes()
{
	static const std::vector<ColourTheme> all = {
		{"blue", 0x1B4FBF, 0x0A1F52, 0x8CC0FF, 0xE6EEFC},  {"dark", 0x2A2C33, 0x0B0C0F, 0xE9E1CF, 0xF2F1EE},
		{"red", 0xB5121B, 0x4A0710, 0xFFC94D, 0xFBEAEA},   {"gold", 0x7A5710, 0x1E1508, 0xF2C14E, 0xFBF3DD},
		{"green", 0x14694A, 0x06281C, 0xF0CB62, 0xE6F3EC}, {"purple", 0x5B2BB8, 0x1E0E46, 0xDDBEFF, 0xEFE8FB},
		{"teal", 0x0E6672, 0x052A33, 0x5FE3D0, 0xE2F3F3},  {"orange", 0xB5420A, 0x431505, 0xFFD08A, 0xFCEDE2},
		{"pink", 0xAD1F66, 0x3F0826, 0xFFC0DA, 0xFCE8F1},  {"silver", 0x24406B, 0x0B172B, 0xD5DEEA, 0xEEF2F7},
	};
	return all;
}

std::string themeToText(const ColourTheme &t)
{
	char text[48];
	std::snprintf(text, sizeof(text), "%06X %06X %06X %06X", t.mid & 0xFFFFFFu, t.deep & 0xFFFFFFu,
		      t.accent & 0xFFFFFFu, t.pale & 0xFFFFFFu);
	return text;
}

bool themeFromText(const std::string &text, ColourTheme &out)
{
	unsigned mid = 0, deep = 0, accent = 0, pale = 0;
	if (text.size() != 27 || std::sscanf(text.c_str(), "%6x %6x %6x %6x", &mid, &deep, &accent, &pale) != 4)
		return false;
	out = {std::string(), mid, deep, accent, pale};
	return true;
}

double luminance(uint32_t c)
{
	return 0.2126 * linear((c >> 16) & 255) + 0.7152 * linear((c >> 8) & 255) + 0.0722 * linear(c & 255);
}

double contrast(uint32_t a, uint32_t b)
{
	const double la = luminance(a), lb = luminance(b);
	return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

uint32_t tinted(uint32_t like, uint32_t hue)
{
	// Toward black or white from the hue itself, until it is as light as the colour it replaces.
	const double want = luminance(like);
	const uint32_t end = luminance(hue) > want ? 0x000000u : 0xFFFFFFu;
	double low = 0.0, high = 1.0;
	for (int i = 0; i < 20; ++i) {
		const double half = (low + high) / 2.0;
		const double got = luminance(mix(hue, end, half));
		const bool enough = end == 0 ? got <= want : got >= want;
		(enough ? high : low) = half;
	}
	return mix(hue, end, high);
}

SlideStyle recolour(const SlideStyle &style, const ColourTheme &t)
{
	SlideStyle s = style;
	if (s.fill == int(Fill::Picture))
		s.fill = int(Fill::Gradient); // the theme's colours instead (the picture is one tap away under Edit)
	const bool light = isLight(s.text);
	s.color1 = light ? t.mid : t.pale;
	s.color2 = light ? t.deep : mix(t.pale, t.accent, 0.12);
	s.color3 = t.accent;
	if (s.fill == int(Fill::Moving)) { // the first one is the ground the others drift over
		s.color1 = t.deep;
		s.color2 = t.mid;
		s.color3 = mix(t.mid, t.accent, 0.25);
	}
	s.accent = light ? t.accent : t.mid;
	if (s.fill == int(Fill::Solid) || s.fill == int(Fill::Gradient)) {
		if (!readable(s.text, s.color1, s.color2)) // coloured words: back to plain ones
			s.text = light ? 0xFFFFFF : 0x15120C;
	}
	return s;
}

ClockLook recolour(const ClockLook &look, const ColourTheme &t)
{
	ClockLook c = look;
	const bool light = isLight(c.text);
	c.panel = light ? t.deep : t.pale;
	c.accent = light ? t.accent : t.mid;
	if (contrast(c.text, c.panel) < 4.5)
		c.text = light ? 0xFFFFFF : 0x15120C;
	return c;
}

ThemePack recolour(const ThemePack &pack, const ColourTheme &t)
{
	ThemePack p = pack;
	p.id = "colours"; // no longer the pack it was
	p.lyrics = recolour(pack.lyrics, t);
	p.scripture = recolour(pack.scripture, t);
	p.clock = recolour(pack.clock, t);
	p.title[kTint] = themeToText(t);
	return p;
}

ThemePack spread(const SlideStyle &look, const ThemePack &now)
{
	const auto carry = [&look](SlideStyle to) {
		slides::copyBackground(look, to);
		to.text = look.text;
		to.accent = look.accent;
		to.font = look.font;
		to.life = look.life;
		return to;
	};
	ThemePack p = now;
	p.id = "colours";
	p.lyrics = carry(now.lyrics);
	p.scripture = carry(now.scripture);
	// Names and the timer take its colours, in tones that suit light words.
	const bool bare = look.fill == int(Fill::None);
	ColourTheme t;
	const bool light = isLight(look.text);
	const uint32_t main = bare ? 0x111110 : light ? look.color1 : look.accent;
	const uint32_t other = bare || !light || look.fill == int(Fill::Solid) ? mix(main, 0x000000, 0.55)
									       : look.color2;
	const auto darkEnough = [](uint32_t c) {
		while (contrast(0xFFFFFF, c) < 4.5)
			c = mix(c, 0x000000, 0.12);
		return c;
	};
	t.mid = darkEnough(main);
	t.deep = darkEnough(other);
	if (luminance(t.deep) > luminance(t.mid))
		std::swap(t.deep, t.mid);
	t.accent = light ? look.accent : look.color1;
	t.pale = light ? mix(look.accent, 0xFFFFFF, 0.88) : look.color1;
	p.title[kTint] = themeToText(t);
	p.clock = recolour(now.clock, t);
	return p;
}

ThemePack randomPack(uint32_t seed, const ThemePack &now)
{
	std::mt19937 random(seed);
	const auto pick = [&random](const auto &list) {
		return *(std::begin(list) + int(random() % uint32_t(std::end(list) - std::begin(list))));
	};
	struct Shape {
		Layout layout;
		Align align;
	};
	static const Shape songs[] = {{Layout::CutBar, Align::Centre},     {Layout::Notch, Align::Centre},
				      {Layout::LowerThird, Align::Centre}, {Layout::Card, Align::Centre},
				      {Layout::Ribbon, Align::Centre},     {Layout::Laurel, Align::Centre}};
	static const Shape verses[] = {{Layout::TabBar, Align::Left},    {Layout::LowerThird, Align::Centre},
				       {Layout::Card, Align::Centre},    {Layout::Tab, Align::Left},
				       {Layout::SidePanel, Align::Left}, {Layout::Torn, Align::Left}};
	static const Font fonts[] = {Font::Modern,  Font::Clean,    Font::Archivo,  Font::Compact,
				     Font::Classic, Font::Playfair, Font::Cormorant};
	static const Texture textures[] = {Texture::None, Texture::None, Texture::Grain, Texture::Ribs,
					   Texture::Gold, Texture::Rays, Texture::Waves};
	static const Fill fills[] = {Fill::Gradient, Fill::Gradient, Fill::Gradient, Fill::Solid};
	static const char *const names[] = {"clean-bar",      "accent-edge",  "split-blocks", "corner-tag",
					    "guest-minister", "modern-pill",  "modern-card",  "ribbed-name",
					    "event-band",     "network-name", "pop-card",     "underline"};

	const ColourTheme theme = pick(colourThemes());
	const Font font = pick(fonts);
	const Texture texture = pick(textures);
	const auto direction = int(random() % uint32_t(slides::kDirectionCount));
	const auto make = [&](const SlideStyle &was, const Shape &shape, Fill fill) {
		SlideStyle s;
		const bool full = was.layout == int(Layout::FullScreen);
		s.layout = full ? was.layout : int(shape.layout);
		s.align = full ? was.align : int(shape.align);
		s.fill = int(fill);
		s.font = int(font);
		s.texture = int(texture);
		s.direction = direction;
		s.sizePercent = was.sizePercent;
		s.textCase = was.textCase;
		s.transition = was.transition;
		s.badge = was.badge;
		return recolour(s, theme);
	};
	ThemePack p;
	p.id = "random";
	p.name = "Random look";
	p.lyrics = make(now.lyrics, pick(songs), pick(fills));
	p.scripture = make(now.scripture, pick(verses), pick(fills));
	p.scripture.label = now.scripture.label.empty() ? "Scripture" : now.scripture.label;
	p.title = {{"base", pick(names)}, {kTint, themeToText(theme)}};
	p.clock.design = int(random() % 8);
	p.clock.text = 0xFFFFFF;
	p.clock = recolour(p.clock, theme);
	return p;
}

} // namespace laycue::packs
