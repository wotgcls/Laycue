// A theme pack: one look for everything on the stream. It says how songs, verses, names and the timer look, so one
// click dresses the whole service. The built-in packs are here; others arrive as ".laycuepack" files (packs/pack-file).
// Pure C++17.
#pragma once

#include "slides/slide-style.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace laycue::packs {

struct ClockLook {
	int design = 0; // the timer's design, as in the Clock panel
	uint32_t text = 0xFFFFFF;
	uint32_t accent = 0xFF8C28;
	uint32_t panel = 0x111110;
	bool operator==(const ClockLook &o) const
	{
		return design == o.design && text == o.text && accent == o.accent && panel == o.panel;
	}
};

struct ThemePack {
	std::string id;     // letters, digits and dashes; says whether two packs are the same one
	std::string name;   // what people read
	std::string note;   // one line: what it suits
	std::string author; // who made it
	slides::SlideStyle lyrics;
	slides::SlideStyle scripture;
	std::map<std::string, std::string> title; // a title template and its colours, as Laycue Titles saves them
	ClockLook clock;
};

const std::vector<ThemePack> &builtInPacks();
const ThemePack *findBuiltIn(const std::string &id);

// Makes a safe id out of a name ("Easter Morning!" -> "easter-morning"). Never empty.
std::string idFromName(const std::string &name);

// Brings a pack read from a file into range: ids, lengths, colours. False if it has no name to show.
bool sanitize(ThemePack &pack);

} // namespace laycue::packs
