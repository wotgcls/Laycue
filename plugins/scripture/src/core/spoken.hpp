// Bible references heard in speech: "john chapter three verse sixteen" -> John 3:16. The words come from the speech
// recogniser (tools/listen), which only listens for the words in listenPhrases(). Pure C++17, tested.
#pragma once

#include "core/bible.hpp"

#include <string>
#include <vector>

namespace laycue::scripture {

// What the recogniser listens for, as a JSON list. Books its dictionary doesn't have are listed by how they sound.
std::string listenPhrases();

struct Heard {
	Reference ref;
	bool complete = false; // more words came after it, so it won't grow ("verse twenty" ... "eight")
};

// Every reference in the words, in the order they were said. `bible` says which chapters and verses exist: what can't
// be is repaired ("1 Corinthians 13:47" is 13:4-7) or left out. `last` is the reference before these words: "verse
// seventeen" and "chapter four" on their own continue from it.
std::vector<Heard> findSpoken(const std::string &words, const Bible &bible, Reference last = Reference());

// The newest suggestions, best for a volunteer: no repeats, newest first, and "John 3" makes way when the verse comes.
class Suggestions {
public:
	static constexpr size_t kMost = 3;
	// Words so far in a sentence that is still going. Returns true if the list changed.
	bool partial(const std::string &words, const Bible &bible, double now);
	// The sentence is over.
	bool final(const std::string &words, const Bible &bible, double now);
	const std::vector<Reference> &list() const { return list_; }
	void remove(const Reference &ref);
	void setLast(const Reference &ref); // the verse on screen: "verse seventeen" goes on from it
	void clear();

private:
	bool take(const std::vector<Heard> &heard, bool all, double now);
	std::vector<Reference> list_;
	std::vector<Reference> inSentence_; // already taken from the sentence that is going on
	Reference last_;                    // before the sentence that is going on
	Reference newest_;                  // after it
	Reference waiting_;                 // at the end of the words so far: taken if nothing changes it for a moment
	double waitingSince_ = 0.0;
};

} // namespace laycue::scripture
