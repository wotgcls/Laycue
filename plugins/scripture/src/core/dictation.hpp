// The second pair of ears for "Listen for verses": ordinary dictation ("Jenny says chapter one, verse one"). It gets
// numbers and whole sentences right but writes Bible names the way they sound. Here those names are repaired, and
// verses that are quoted without their reference are found by their words. Pure C++17, tested.
#pragma once

#include "core/bible.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace laycue::scripture {

// "chapter four, verse thirteen" with a name in front of it that is no book Laycue can make out.
struct Unnamed {
	int chapter = 0;
	int verse = 0;
};

struct Dictated {
	std::string words;            // for findSpoken(): "genesis chapter one verse one [unk]"
	std::vector<Unnamed> unnamed; // and the numbers whose book is missing or only a guess
};

Dictated readDictation(const std::string &text);

// 0 = sounds the same as the book, 1 = nothing like it. Written without spaces: "colorsiens", "colossians".
double soundDistance(const std::string &a, const std::string &b);

// Finds the verse somebody is quoting, from the pairs of words in it. Building it takes a moment: do it off the UI.
class QuoteIndex {
public:
	explicit QuoteIndex(const Bible &bible);
	// The verse that the last words come from, or an invalid reference when they aren't clearly from one.
	Reference find(const std::string &text, double *score = nullptr) const;

private:
	uint32_t idOf(const std::string &word) const; // 0 = not in the Bible
	std::unordered_map<std::string, uint32_t> ids_;
	std::vector<std::pair<uint32_t, uint32_t>> pairs_; // two words -> verse, sorted
	std::vector<uint32_t> often_;                      // how many times each word is in the Bible
	std::vector<Reference> verses_;
};

} // namespace laycue::scripture
