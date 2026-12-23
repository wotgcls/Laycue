#include "packs/theme-pack.hpp"

#include <algorithm>
#include <cctype>

namespace laycue::packs {

namespace {

using slides::AccentLine;
using slides::Align;
using slides::Direction;
using slides::Fill;
using slides::Font;
using slides::Layout;
using slides::SlideStyle;
using slides::TextCase;
using slides::Texture;

SlideStyle look(Layout layout, Fill fill, uint32_t c1, uint32_t c2, uint32_t text, uint32_t accent, Align align,
		Font font, Texture texture = Texture::None, Direction direction = Direction::Diagonal)
{
	SlideStyle s;
	s.layout = int(layout);
	s.fill = int(fill);
	s.color1 = c1;
	s.color2 = c2;
	s.text = text;
	s.accent = accent;
	s.align = int(align);
	s.font = int(font);
	s.texture = int(texture);
	s.direction = int(direction);
	return s;
}

SlideStyle labelled(SlideStyle s, const char *label)
{
	s.label = label;
	return s;
}

SlideStyle capitals(SlideStyle s)
{
	s.textCase = int(TextCase::Upper);
	return s;
}

SlideStyle sized(SlideStyle s, int percent)
{
	s.sizePercent = percent;
	return s;
}

std::vector<ThemePack> buildAll()
{
	std::vector<ThemePack> all;
	const auto add = [&](const char *id, const char *name, const char *note, SlideStyle lyrics,
			     SlideStyle scripture, std::map<std::string, std::string> title, ClockLook clock) {
		all.push_back(
			{id, name, note, "Laycue", std::move(lyrics), std::move(scripture), std::move(title), clock});
	};

	add("devotion", "Devotion", "Gold tab on red. Daily prayer and Bible study.",
	    look(Layout::CutBar, Fill::Gradient, 0xFFC21A, 0xF29A0C, 0x15120C, 0x1C1712, Align::Centre, Font::Modern,
		 Texture::None, Direction::Down),
	    labelled(look(Layout::TabBar, Fill::Gradient, 0xFF1212, 0x8E0E54, 0xFFFFFF, 0xF2B01E, Align::Left,
			  Font::Modern, Texture::None, Direction::Down),
		     "Scripture"),
	    {{"base", "guest-minister"},
	     {"panel", "#D5101FFF"},
	     {"accent", "#F2B01EFF"},
	     {"shape2", "#FFFFFFFF"},
	     {"ink", "#3A0A12FF"}},
	    {2, 0xFFFFFF, 0xF2B01E, 0x8E0E1E});

	add("prism", "Prism", "Orange melting into indigo, with ribs of glass. Camps and conferences.",
	    look(Layout::Notch, Fill::Solid, 0x0B0A16, 0x0B0A16, 0xFFFFFF, 0xFF7A45, Align::Centre, Font::Archivo),
	    labelled(look(Layout::TabBar, Fill::Gradient, 0x3320C9, 0xB8467F, 0xFFFFFF, 0xFFB08A, Align::Left,
			  Font::Archivo, Texture::Ribs, Direction::Across),
		     "Scripture"),
	    {{"base", "ribbed-name"}, {"panel", "#4B2BF0FF"}, {"accent", "#FF7A45FF"}, {"shape2", "#C99AF5FF"}},
	    {6, 0xFFFFFF, 0xFF7A45, 0x2A1799});

	add("camp-fire", "Camp Fire", "Red to midnight with sparks. Big nights.",
	    capitals(look(Layout::TopReference, Fill::Solid, 0x120307, 0x120307, 0xFFFFFF, 0xFFD86B, Align::Centre,
			  Font::Anton)),
	    labelled(look(Layout::TabBar, Fill::Gradient, 0xA31216, 0x12156B, 0xFFFFFF, 0xFFD86B, Align::Left,
			  Font::Clean, Texture::Gold, Direction::Across),
		     "Scripture"),
	    {{"base", "event-band"}, {"panel", "#12156BFF"}, {"accent", "#B01618FF"}, {"shape2", "#FFD86BFF"}},
	    {6, 0xFFFFFF, 0xFFD86B, 0x4A0A18});

	add("crimson", "Crimson", "A solid red bar with a white tab. Sunday service.",
	    look(Layout::Notch, Fill::Solid, 0x000000, 0x000000, 0xFFFFFF, 0xC4121E, Align::Centre, Font::Archivo),
	    labelled(look(Layout::TabBar, Fill::Solid, 0xB20F1C, 0xB20F1C, 0xFFFFFF, 0xFFFFFF, Align::Left,
			  Font::Archivo),
		     "Scripture"),
	    {{"base", "speaker-wall"}, {"panel", "#C4121EFF"}, {"accent", "#7DF0C4FF"}},
	    {2, 0xFFFFFF, 0xC4121E, 0x14090B});

	add("quiet-room", "Quiet Room", "No boxes, only soft shade and white words.",
	    look(Layout::TopReference, Fill::Solid, 0x000000, 0x000000, 0xFFFFFF, 0xFFFFFF, Align::Centre,
		 Font::Modern),
	    look(Layout::SideFade, Fill::Solid, 0x05070C, 0x05070C, 0xFFFFFF, 0xE6E2D8, Align::Left, Font::Modern),
	    {{"base", "hairline"}, {"accent", "#FFFFFFFF"}, {"text", "#FFFFFFFF"}, {"subtext", "#FFFFFFCC"}},
	    {7, 0xFFFFFF, 0xFFFFFF, 0x05070C});

	add("upper-room", "Upper Room", "The reference in bold capitals above a small verse.",
	    capitals(sized(look(Layout::LowerThird, Fill::None, 0x000000, 0x000000, 0xFFFFFF, 0xFFFFFF, Align::Centre,
				Font::Archivo),
			   80)),
	    look(Layout::TopReference, Fill::Solid, 0x07090F, 0x07090F, 0xFFFFFF, 0xFFE14A, Align::Centre,
		 Font::Archivo),
	    {{"base", "underline"}, {"accent", "#FFE14AFF"}, {"text", "#FFFFFFFF"}}, {0, 0xFFFFFF, 0xFFE14A, 0x07090F});

	add("study-page", "Study Page", "A white Bible page beside the speaker. Teaching.",
	    look(Layout::Strips, Fill::Solid, 0xFFFFFF, 0xFFFFFF, 0x111111, 0xFFFFFF, Align::Centre, Font::Archivo),
	    labelled(look(Layout::SidePanel, Fill::Solid, 0xFBF7EE, 0xFBF7EE, 0x221B14, 0x9A2F22, Align::Left,
			  Font::Classic, Texture::Paper),
		     "Scripture"),
	    {{"base", "accent-edge"}, {"panel", "#FBF7EEFF"}, {"accent", "#9A2F22FF"}, {"text", "#221B14FF"}},
	    {4, 0x221B14, 0x9A2F22, 0xFBF7EE});

	add("confession", "Confession", "A tall colour panel beside the camera, for words everyone says.",
	    look(Layout::Notch, Fill::Gradient, 0x0A2C5E, 0x0F5C8C, 0xFFFFFF, 0x4ED6C1, Align::Centre, Font::Modern,
		 Texture::None, Direction::Across),
	    labelled(look(Layout::SidePanel, Fill::Gradient, 0x0F5C8C, 0x0A1F4E, 0xFFFFFF, 0x4ED6C1, Align::Left,
			  Font::Modern, Texture::Waves, Direction::Down),
		     "Confession"),
	    {{"base", "modern-pill"},
	     {"panel", "#0F5C8CFF"},
	     {"accent", "#0A2C5EFF"},
	     {"shape2", "#4ED6C1FF"},
	     {"ink", "#06223AFF"}},
	    {5, 0xFFFFFF, 0x4ED6C1, 0x0A2C5E});

	add("christmas", "Christmas", "Evergreen, gold and falling snow.",
	    look(Layout::CutBar, Fill::Gradient, 0x0C4A32, 0x062A1E, 0xFFF6E0, 0xE2B24A, Align::Centre, Font::Playfair,
		 Texture::Snow, Direction::Down),
	    labelled(look(Layout::TabBar, Fill::Gradient, 0x0F5A3C, 0x05251B, 0xFFF8E8, 0xE2B24A, Align::Left,
			  Font::Playfair, Texture::Snow, Direction::Down),
		     "The Good News"),
	    {{"base", "event-band"},
	     {"panel", "#062A1EFF"},
	     {"accent", "#8E1220FF"},
	     {"shape2", "#F2CE73FF"},
	     {"display", "playfair-display"}},
	    {6, 0xFFF6E0, 0xE2B24A, 0x062A1E});

	add("crossover", "Crossover Night", "Black and gold leaf. New Year's Eve.",
	    capitals(look(Layout::Notch, Fill::Gradient, 0x15110A, 0x000000, 0xFFF3D6, 0xD9A63A, Align::Centre,
			  Font::Modern, Texture::Gold, Direction::Down)),
	    labelled(look(Layout::TabBar, Fill::Gradient, 0x1E170C, 0x050403, 0xFFF3D6, 0xD9A63A, Align::Left,
			  Font::Playfair, Texture::Gold, Direction::Down),
		     "The Word"),
	    {{"base", "ribbed-name"}, {"panel", "#17120AFF"}, {"accent", "#B07F22FF"}, {"shape2", "#F5D27AFF"}},
	    {3, 0xFFF3D6, 0xD9A63A, 0x0B0906});
	return all;
}

} // namespace

const std::vector<ThemePack> &builtInPacks()
{
	static const std::vector<ThemePack> all = buildAll();
	return all;
}

const ThemePack *findBuiltIn(const std::string &id)
{
	for (const ThemePack &pack : builtInPacks()) {
		if (pack.id == id)
			return &pack;
	}
	return nullptr;
}

std::string idFromName(const std::string &name)
{
	std::string id;
	for (const char c : name) {
		const auto u = static_cast<unsigned char>(c);
		if (u < 128 && std::isalnum(u))
			id += char(std::tolower(u));
		else if (!id.empty() && id.back() != '-')
			id += '-';
		if (id.size() >= 48)
			break;
	}
	while (!id.empty() && id.back() == '-')
		id.pop_back();
	return id.empty() ? "pack" : id;
}

bool sanitize(ThemePack &pack)
{
	const auto cut = [](std::string &text, size_t most) {
		text.erase(std::remove_if(text.begin(), text.end(),
					  [](char c) { return static_cast<unsigned char>(c) < 32; }),
			   text.end());
		if (text.size() > most) {
			while (most > 0 && (static_cast<unsigned char>(text[most]) & 0xC0) == 0x80)
				--most;
			text.resize(most);
		}
	};
	cut(pack.name, 60);
	cut(pack.note, 140);
	cut(pack.author, 60);
	if (pack.name.find_first_not_of(' ') == std::string::npos)
		return false;
	pack.id = idFromName(pack.id.empty() ? pack.name : pack.id); // it becomes a file name: nothing odd gets in
	slides::sanitize(pack.lyrics);
	slides::sanitize(pack.scripture);
	pack.clock.design = std::clamp(pack.clock.design, 0, 7);
	pack.clock.text &= 0xFFFFFF;
	pack.clock.accent &= 0xFFFFFF;
	pack.clock.panel &= 0xFFFFFF;
	while (pack.title.size() > 24)
		pack.title.erase(std::prev(pack.title.end()));
	return true;
}

} // namespace laycue::packs
