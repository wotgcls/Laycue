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
// Three things listen at the same time: Names only knows the words of references, Words takes dictation, and Quote
// knows the Bible's text. What two of them agree on pushes out the other guesses from the same moment.
class Suggestions {
public:
	enum Ear { Names, Words, Quote };
	static constexpr size_t kMost = 3;
	// Words so far in a sentence that is still going. Returns true if the list changed.
	bool partial(const std::string &words, const Bible &bible, double now, Ear ear = Names);
	// The sentence is over.
	bool final(const std::string &words, const Bible &bible, double now, Ear ear = Names);
	// "chapter four, verse thirteen" heard by Words, with a book it can't make out: Names may know it.
	bool unnamed(int chapter, int verse, const Bible &bible, double now);
	// This verse is being quoted.
	bool quoted(const Reference &ref, double now);
	std::vector<Reference> list() const;
	void remove(const Reference &ref);  // the operator took it, or doesn't want it: it doesn't come straight back
	void setLast(const Reference &ref); // the verse on screen: "verse seventeen" goes on from it
	void clear();

private:
	struct Item {
		Reference ref;
		double at = 0.0;
		int heardBy = 0; // one bit for each Ear
	};
	struct Sentence {
		std::vector<Reference> taken; // already taken from the sentence that is going on
		Reference last;               // before it
		Reference newest;             // after it
		double newestAt = -100.0;
		bool started = false;
		Reference waiting; // at the end of the words so far: taken if nothing changes it for a moment
		double waitingSince = 0.0;
	};
	struct Numbers {
		int chapter = 0, verse = 0;
		double at = -100.0;
	};
	bool take(const std::vector<Heard> &heard, bool all, const Bible &bible, double now, Ear ear);
	void begin(Sentence &sentence, double now);
	bool put(const Reference &ref, int heardBy, double now);
	bool unsay(const Reference &ref, Ear ear);
	bool combine(const Bible &bible, double now);

	std::vector<Item> items_;
	Sentence ears_[2];       // Names and Words
	Numbers numbers_;        // waiting for a book
	Numbers said_;           // the last ones, waiting or not
	std::vector<Item> done_; // removed by the operator a moment ago
	Reference quote_;
	double quoteAt_ = -100.0;
};

} // namespace laycue::scripture
