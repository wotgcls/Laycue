// A set of slides: pictures in order, made from a PowerPoint file or opened as pictures. Pure C++.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace laycue::present {

struct Deck {
	std::string id; // also its folder's name
	std::string title;
	std::vector<std::string> slides; // full paths, in order
	bool operator==(const Deck &o) const { return id == o.id && title == o.title && slides == o.slides; }
};

enum class FileKind { Presentation, Picture, Other };
FileKind kindOf(const std::string &fileName); // by its ending

// How many slides a .pptx holds, read from its table of contents. 0 when it is not one (or an older .ppt).
int slidesInPptx(const std::vector<uint8_t> &file);

// "Slide2.png" before "Slide10.png", whatever the letters' case.
bool naturalLess(const std::string &a, const std::string &b);

// The slide `direction` steps from `current`; stays on the first and the last. -1 when there are none.
int stepSlide(int current, int count, int direction);

// A folder name made from a title ("Sunday Sermon!" -> "sunday-sermon"), different from those in `taken`.
std::string deckId(const std::string &title, const std::vector<std::string> &taken);

} // namespace laycue::present
