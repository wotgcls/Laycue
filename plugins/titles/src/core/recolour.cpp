#include "core/recolour.hpp"

#include <algorithm>

namespace laycue::titles {

namespace {

uint32_t number(const Rgba &c)
{
	return (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | uint32_t(c.b);
}

Rgba colour(uint32_t value, uint8_t alpha)
{
	return {uint8_t(value >> 16), uint8_t(value >> 8), uint8_t(value), alpha};
}

bool isGrey(const Rgba &c)
{
	return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) < 40;
}

} // namespace

Palette recolour(const Palette &from, const packs::ColourTheme &t)
{
	Palette p = from;
	const double bar = packs::luminance(number(from.panel));
	if (from.panel.a > 0)
		p.panel = colour(bar > 0.35 ? t.pale : bar < 0.03 ? t.deep : t.mid, from.panel.a);
	const auto shape = [&t](const Rgba &c) {
		if (isGrey(c))
			return c;
		const uint32_t hue = packs::luminance(number(c)) < 0.25 ? t.mid : t.accent;
		return colour(packs::tinted(number(c), hue), c.a);
	};
	p.accent = shape(from.accent);
	if (from.panel.a > 128 && bar > 0.35 && !isGrey(from.accent))
		p.accent = colour(t.mid, from.accent.a); // on a light bar the theme's strong colour carries it
	p.shape2 = shape(from.shape2);
	p.shape3 = shape(from.shape3);
	p.ink = shape(from.ink);
	p.text = shape(from.text);
	p.subtext = shape(from.subtext);
	// The name reads at least as well as it did.
	const double before = std::min(4.5, packs::contrast(number(from.text), number(from.panel)));
	if (from.panel.a > 128 && packs::contrast(number(p.text), number(p.panel)) < before)
		p.text = colour(packs::luminance(number(p.panel)) < 0.2 ? 0xFFFFFF : 0x111110, from.text.a);
	return p;
}

} // namespace laycue::titles
