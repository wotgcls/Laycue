#include "core/spoken.hpp"

#include <algorithm>
#include <map>
#include <sstream>

namespace laycue::scripture {

namespace {

struct Name {
	const char *words;
	int book;   // the first book of that name
	int volume; // how many there are: 2 for Samuel
	bool soundsLike = false;
};

constexpr int kPsalms = 19, kIsaiah = 23, kNehemiah = 16, kJohn = 43, kFirstJohn = 62;

// Names as said, and how the recogniser writes the seven its dictionary doesn't have.
const std::vector<Name> &names()
{
	static const std::vector<Name> all = {
		{"genesis", 1, 1},
		{"exodus", 2, 1},
		{"leviticus", 3, 1},
		{"numbers", 4, 1},
		{"deuteronomy", 5, 1},
		{"joshua", 6, 1},
		{"judges", 7, 1},
		{"ruth", 8, 1},
		{"samuel", 9, 2},
		{"kings", 11, 2},
		{"chronicles", 13, 2},
		{"ezra", 15, 1},
		{"nehemiah", 16, 1},
		{"esther", 17, 1},
		{"job", 18, 1},
		{"psalm", 19, 1},
		{"psalms", 19, 1},
		{"proverbs", 20, 1},
		{"ecclesiastes", 21, 1},
		{"song of solomon", 22, 1},
		{"song of songs", 22, 1},
		{"isaiah", 23, 1},
		{"jeremiah", 24, 1},
		{"lamentations", 25, 1},
		{"ezekiel", 26, 1},
		{"daniel", 27, 1},
		{"hosea", 28, 1},
		{"joel", 29, 1},
		{"amos", 30, 1},
		{"obadiah", 31, 1},
		{"jonah", 32, 1},
		{"micah", 33, 1},
		{"nahum", 34, 1},
		{"zephaniah", 36, 1},
		{"malachi", 39, 1},
		{"matthew", 40, 1},
		{"mark", 41, 1},
		{"luke", 42, 1},
		{"john", 43, 1},
		{"acts", 44, 1},
		{"romans", 45, 1},
		{"corinthians", 46, 2},
		{"ephesians", 49, 1},
		{"timothy", 54, 2},
		{"titus", 56, 1},
		{"philemon", 57, 1},
		{"hebrews", 58, 1},
		{"james", 59, 1},
		{"peter", 60, 2},
		{"jude", 65, 1},
		{"revelation", 66, 1},
		{"revelations", 66, 1},
		// How it writes the seven it does not know. They are books only when "chapter" follows.
		{"have back cook", 35, 1, true},
		{"how back cook", 35, 1, true},
		{"back cook", 35, 1, true},
		{"cuckoo", 35, 1, true},
		{"cook", 35, 1, true},
		{"hagi", 37, 1, true},
		{"hagee", 37, 1, true},
		{"here guy", 37, 1, true},
		{"hey guy", 37, 1, true},
		{"guy", 37, 1, true},
		{"zachariah", 38, 1, true},
		{"zakaria", 38, 1, true},
		{"zakariya", 38, 1, true},
		{"girl asians", 48, 1, true},
		{"gal asians", 48, 1, true},
		{"go lesions", 48, 1, true},
		{"malaysians", 48, 1, true},
		{"asians", 48, 1, true},
		{"lesions", 48, 1, true},
		{"philippines", 50, 1, true},
		{"philippine", 50, 1, true},
		{"libyans", 50, 1, true},
		{"call lotions", 51, 1, true},
		{"coal lotions", 51, 1, true},
		{"collisions", 51, 1, true},
		{"lotions", 51, 1, true},
		{"so lonely and", 52, 2, true},
		{"still only and", 52, 2, true},
		{"lonely and", 52, 2, true},
		{"lonely", 52, 2, true},
		{"slovenians", 52, 2, true},
		{"estonians", 52, 2, true},
	};
	return all;
}

int unitOf(const std::string &w) // 1-19
{
	static const std::map<std::string, int> all = {
		{"one", 1},      {"two", 2},        {"three", 3},     {"four", 4},      {"five", 5},
		{"six", 6},      {"seven", 7},      {"eight", 8},     {"nine", 9},      {"ten", 10},
		{"eleven", 11},  {"twelve", 12},    {"thirteen", 13}, {"fourteen", 14}, {"fifteen", 15},
		{"sixteen", 16}, {"seventeen", 17}, {"eighteen", 18}, {"nineteen", 19},
	};
	const auto it = all.find(w);
	return it == all.end() ? 0 : it->second;
}

int tensOf(const std::string &w)
{
	static const std::map<std::string, int> all = {{"twenty", 20}, {"thirty", 30},  {"forty", 40},  {"fifty", 50},
						       {"sixty", 60},  {"seventy", 70}, {"eighty", 80}, {"ninety", 90}};
	const auto it = all.find(w);
	return it == all.end() ? 0 : it->second;
}

int ordinalOf(const std::string &w)
{
	if (w == "first" || w == "one")
		return 1;
	if (w == "second" || w == "two")
		return 2;
	return w == "third" || w == "three" ? 3 : 0;
}

struct Token {
	enum Kind { Unknown, Word, Book, Number } kind = Word;
	std::string word;
	int number = 0; // Number, or the first book of a name
	int volumes = 1;
	bool soundsLike = false;
	bool split = false; // a tens and a unit ("forty seven"), which can also be "four to seven"
};

std::vector<std::string> split(const std::string &text)
{
	std::vector<std::string> out;
	std::istringstream in(text);
	std::string w;
	while (in >> w)
		out.push_back(w);
	return out;
}

std::vector<Token> tokensOf(const std::string &text)
{
	static const std::vector<std::pair<std::vector<std::string>, Name>> known = [] {
		std::vector<std::pair<std::vector<std::string>, Name>> all;
		for (const Name &n : names())
			all.push_back({split(n.words), n});
		std::stable_sort(all.begin(), all.end(),
				 [](const auto &a, const auto &b) { return a.first.size() > b.first.size(); });
		return all;
	}();
	const std::vector<std::string> w = split(text);
	std::vector<Token> out;
	for (size_t i = 0; i < w.size();) {
		Token t;
		t.word = w[i];
		size_t used = 0;
		for (const auto &[words, name] : known) {
			if (i + words.size() <= w.size() &&
			    std::equal(words.begin(), words.end(), w.begin() + long(i))) {
				t.kind = Token::Book;
				t.number = name.book;
				t.volumes = name.volume;
				t.soundsLike = name.soundsLike;
				used = words.size();
				break;
			}
		}
		if (used == 0 && w[i] == "[unk]") {
			t.kind = Token::Unknown;
			used = 1;
		}
		if (used == 0) {
			const auto at = [&](size_t k) {
				return k < w.size() ? w[k] : std::string();
			};
			// 1-99 from position k: its value and how many words it took.
			const auto small = [&](size_t k, size_t &took) {
				if (const int tens = tensOf(at(k))) {
					const int unit = unitOf(at(k + 1));
					const bool both = unit > 0 && unit < 10;
					took = both ? 2 : 1;
					return tens + (both ? unit : 0);
				}
				took = 1;
				return unitOf(at(k));
			};
			size_t took = 0;
			int n = small(i, took);
			if (at(i) == "hundred" || (n == 1 && at(i + 1) == "hundred")) {
				used = at(i) == "hundred" ? 1 : 2;
				n = 100;
				const size_t rest = i + used + (at(i + used) == "and" ? 1 : 0);
				if (const int more = small(rest, took)) {
					n += more;
					used = rest - i + took;
				}
			} else if (n > 0) {
				used = took;
				t.split = took == 2;
			}
			if (n > 0) {
				t.kind = Token::Number;
				t.number = n;
			}
		}
		out.push_back(t);
		i += std::max<size_t>(used, 1);
	}
	return out;
}

// Names people have too: a number after them isn't enough ("mark, two of you"), it takes "chapter" or a verse.
bool isAlsoAName(int book)
{
	static const int all[] = {4, 6, 7, 8, 17, 18, 27, 29, 30, 40, 41, 42, 43, 44, 59, 60, 65};
	return std::find(std::begin(all), std::end(all), book) != std::end(all);
}

class Reader {
public:
	Reader(const std::string &words, const Bible &bible, const Reference &last)
		: t_(tokensOf(words)),
		  bible_(bible),
		  last_(last)
	{
	}

	std::vector<Heard> read()
	{
		for (size_t i = 0; i < t_.size();) {
			size_t next = i + 1;
			if (t_[i].kind == Token::Book)
				next = std::max(next, readBook(i));
			else if (is(i, "song"))
				next = std::max(next, readPsalmHeardAsSong(i));
			else if (is(i, "chapter") && last_.book > 0)
				next = std::max(next, readChapter(i));
			else if (isVerse(i) && last_.valid())
				next = std::max(next, readVerse(i));
			else if (is(i, "next") && isVerse(i + 1) && last_.valid() && last_.verseFrom > 0)
				next = std::max(next, readNext(i));
			i = next;
		}
		return out_;
	}

private:
	bool is(size_t i, const char *word) const
	{
		return i < t_.size() && t_[i].kind == Token::Word && t_[i].word == word;
	}
	bool isVerse(size_t i) const { return is(i, "verse") || is(i, "verses"); }
	bool isNumber(size_t i) const { return i < t_.size() && t_[i].kind == Token::Number; }
	bool isUnknown(size_t i) const { return i < t_.size() && t_[i].kind == Token::Unknown; }

	int chapters(int book) const { return bible_.chapterCount(book); }
	int verses(int book, int chapter) const
	{
		return chapter > 0 && chapter <= chapters(book) ? bible_.verseCount(book, chapter) : 0;
	}

	// After the chapter: "[verse] sixteen [to eighteen]". Moves `i` past what it used.
	bool verseAfter(size_t &i, Reference &ref) const
	{
		size_t k = i;
		if (isUnknown(k) && isVerse(k + 1))
			++k; // "chapter three, and if you have it, verse sixteen"
		const bool plural = is(k, "verses");
		const bool said = isVerse(k);
		if (said)
			++k;
		if (!isNumber(k))
			return false;
		const int count = verses(ref.book, ref.chapter);
		int from = t_[k].number;
		if (from > count) {
			// "verses four to seven" said fast is heard as "forty seven".
			const int a = from / 10, b = from % 10;
			if (!(plural && t_[k].split && a < b && b <= count))
				return false;
			ref.verseFrom = a;
			ref.verseTo = b;
			i = k + 1;
			return true;
		}
		ref.verseFrom = from;
		++k;
		const bool to = is(k, "to") || is(k, "through");
		if ((to || (is(k, "and") && said)) && (isNumber(k + 1) || (isVerse(k + 1) && isNumber(k + 2)))) {
			const size_t at = isNumber(k + 1) ? k + 1 : k + 2;
			const int end = t_[at].number;
			// "eight and nine" goes on; "eight and twenty" is something else.
			if (end > from && end <= count && (to || end == from + 1)) {
				ref.verseTo = end;
				k = at + 1;
			}
		}
		i = k;
		return true;
	}

	void add(Reference ref, size_t end)
	{
		Heard h;
		h.ref = ref;
		// "one hundred and", "four to": the number goes on.
		const bool more = is(end, "and") || is(end, "to") || is(end, "through") || is(end, "hundred");
		h.complete = end < t_.size() && !(more && end + 1 == t_.size());
		out_.push_back(h);
		last_ = ref;
	}

	// The chapter and verse of one possible book, from position `i` (after the name). 0 if they don't fit it.
	size_t readNumbers(size_t i, int book, bool sure)
	{
		const int count = chapters(book);
		if (count <= 0)
			return 0;
		size_t k = i;
		Reference ref;
		ref.book = book;
		if (count == 1) { // Jude has one chapter: "Jude three", "Jude verse three"
			ref.chapter = 1;
			const bool said = is(k, "chapter");
			if (said) {
				if (!isNumber(k + 1) || t_[k + 1].number != 1)
					return 0;
				k += 2;
			}
			if (!verseAfter(k, ref) && !said)
				return 0;
			if (!said && !isVerse(i) && isAlsoAName(book))
				return 0;
			add(ref, k);
			return k;
		}
		if (isUnknown(k) && is(k + 1, "chapter"))
			++k; // "Romans, if you have it, chapter eight"
		const bool said = is(k, "chapter");
		if (said)
			++k;
		if (isNumber(k)) {
			ref.chapter = t_[k].number;
			++k;
		} else if (said && (is(k, "to")) && isVerse(k + 1)) {
			ref.chapter = 2; // "chapter two" heard as "to"
			++k;
		} else {
			return 0;
		}
		// "Psalm one nineteen" is 119.
		if (book == kPsalms && ref.chapter == 1 && isNumber(k) && t_[k].number > verses(book, 1) &&
		    t_[k].number <= 50) {
			ref.chapter = 100 + t_[k].number;
			++k;
		}
		if (ref.chapter > count)
			return 0;
		const bool verse = verseAfter(k, ref);
		if (!verse && !said && !sure && isAlsoAName(book))
			return 0;
		add(ref, k);
		return k;
	}

	size_t readBook(size_t i)
	{
		const Token &t = t_[i];
		const int before = i > 0 ? ordinalOf(t_[i - 1].word) : 0;
		const size_t next = i + 1;
		if (t.soundsLike && !is(next, "chapter"))
			return 0;
		if (t.number == kJohn) {
			if (before > 0) {
				if (const size_t end = readNumbers(next, kFirstJohn + before - 1, true))
					return end;
			}
			return readNumbers(next, kJohn, false); // "to John chapter three" is heard as "two John"
		}
		if (t.volumes > 1) {
			if (before > 0 && before <= t.volumes)
				return readNumbers(next, t.number + before - 1, true);
			// "Corinthians chapter five": the operator picks which one.
			const size_t second = readNumbers(next, t.number + 1, false);
			return std::max(second, readNumbers(next, t.number, false));
		}
		if (const size_t end = readNumbers(next, t.number, false))
			return end;
		// Nehemiah stops at 13: a higher chapter was Isaiah.
		return t.number == kNehemiah ? readNumbers(next, kIsaiah, false) : 0;
	}

	size_t readPsalmHeardAsSong(size_t i)
	{
		const bool sure = is(i + 1, "chapter") || (isNumber(i + 1) && (t_[i + 1].number > 8 || isVerse(i + 2)));
		return sure ? readNumbers(i + 1, kPsalms, true) : 0;
	}

	size_t readChapter(size_t i) { return readNumbers(i, last_.book, true); }

	size_t readVerse(size_t i)
	{
		Reference ref;
		ref.book = last_.book;
		ref.chapter = last_.chapter;
		size_t k = i;
		if (!verseAfter(k, ref))
			return 0;
		add(ref, k);
		return k;
	}

	size_t readNext(size_t i)
	{
		Reference ref = last_;
		ref.verseFrom = std::max(last_.verseFrom, last_.verseTo);
		ref.verseTo = 0;
		if (!nextVerse(bible_, ref))
			return 0;
		add(ref, i + 2);
		return i + 2;
	}

	std::vector<Token> t_;
	const Bible &bible_;
	Reference last_;
	std::vector<Heard> out_;
};

bool has(const std::vector<Reference> &all, const Reference &ref)
{
	return std::find(all.begin(), all.end(), ref) != all.end();
}

} // namespace

std::string listenPhrases()
{
	std::vector<std::string> all;
	for (const Name &n : names()) {
		all.push_back(n.words);
		all.push_back(std::string(n.words) + " chapter");
	}
	static const char *units[] = {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
	std::vector<std::string> numbers(std::begin(units), std::end(units));
	for (const char *w : {"ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen",
			      "eighteen", "nineteen"})
		numbers.push_back(w);
	for (const char *tens : {"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"}) {
		numbers.push_back(tens);
		for (const char *unit : units)
			numbers.push_back(std::string(tens) + " " + unit);
	}
	for (const std::string &w : numbers) {
		all.push_back(w);
		all.push_back("chapter " + w);
		all.push_back("verse " + w);
	}
	for (const char *w : {"hundred", "one hundred and", "first", "second", "third", "chapter", "verse", "verses",
			      "to", "through", "and", "song", "next verse", "[unk]"})
		all.push_back(w);
	std::string json = "[";
	for (const std::string &w : all)
		json += (json.size() > 1 ? ", \"" : "\"") + w + "\"";
	return json + "]";
}

std::vector<Heard> findSpoken(const std::string &words, const Bible &bible, Reference last)
{
	return Reader(words, bible, last).read();
}

bool Suggestions::take(const std::vector<Heard> &heard, bool all, double now)
{
	constexpr double kSettled = 0.7;
	bool changed = false;
	Reference open;
	// The words are heard better as the sentence goes on: what they no longer say goes away again.
	for (size_t i = 0; i < inSentence_.size();) {
		const Reference ref = inSentence_[i];
		if (std::any_of(heard.begin(), heard.end(), [&](const Heard &h) { return h.ref == ref; })) {
			++i;
			continue;
		}
		inSentence_.erase(inSentence_.begin() + long(i));
		remove(ref);
		changed = true;
	}
	for (const Heard &h : heard) {
		if (has(inSentence_, h.ref))
			continue;
		if (!all && !h.complete) {
			// It may still grow. When the words stay the same for a moment, it is what was meant.
			if (!(waiting_ == h.ref)) {
				waiting_ = h.ref;
				waitingSince_ = now;
			}
			open = h.ref;
			if (now - waitingSince_ < kSettled)
				continue;
		}
		inSentence_.push_back(h.ref);
		// "John 3", then the verse; "verse 16", then "to 18": the fuller one takes its place.
		list_.erase(std::remove_if(list_.begin(), list_.end(),
					   [&](const Reference &r) {
						   const bool same = r.book == h.ref.book && r.chapter == h.ref.chapter;
						   return r == h.ref ||
							  (same &&
							   (r.verseFrom == 0 ||
							    (r.verseFrom == h.ref.verseFrom && r.verseTo == 0)));
					   }),
			    list_.end());
		list_.insert(list_.begin(), h.ref);
		if (list_.size() > kMost)
			list_.resize(kMost);
		newest_ = h.ref;
		changed = true;
	}
	if (!open.valid())
		waiting_ = Reference();
	return changed;
}

bool Suggestions::partial(const std::string &words, const Bible &bible, double now)
{
	return take(findSpoken(words, bible, last_), false, now);
}

bool Suggestions::final(const std::string &words, const Bible &bible, double now)
{
	const bool changed = take(findSpoken(words, bible, last_), true, now);
	inSentence_.clear();
	waiting_ = Reference();
	last_ = newest_;
	return changed;
}

void Suggestions::setLast(const Reference &ref)
{
	newest_ = ref;
	if (inSentence_.empty())
		last_ = ref;
}

void Suggestions::remove(const Reference &ref)
{
	list_.erase(std::remove(list_.begin(), list_.end(), ref), list_.end());
}

void Suggestions::clear()
{
	list_.clear();
	inSentence_.clear();
	last_ = Reference();
	newest_ = Reference();
	waiting_ = Reference();
}

} // namespace laycue::scripture
