#include "core/dictation.hpp"

#include "core/books.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <set>

namespace laycue::scripture {

namespace {

bool oneOf(const std::string &w, const std::set<std::string> &all)
{
	return all.count(w) > 0;
}

// Lower-case words; "7" becomes "seven", so that numbers have one form.
std::vector<std::string> wordsOf(const std::string &text)
{
	static const char *units[] = {"",         "one",     "two",     "three",     "four",     "five",    "six",
				      "seven",    "eight",   "nine",    "ten",       "eleven",   "twelve",  "thirteen",
				      "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
	static const char *tens[] = {"",      "",      "twenty",  "thirty", "forty",
				     "fifty", "sixty", "seventy", "eighty", "ninety"};
	std::vector<std::string> out;
	std::string w;
	const auto flush = [&]() {
		if (w.empty())
			return;
		if (w[0] >= '0' && w[0] <= '9') {
			int n = w.size() < 4 ? std::stoi(w) : 0;
			if (n > 200 && n % 100 > 0) { // "John 316"
				out.push_back(units[n / 100]);
				n %= 100;
			}
			if (n >= 100 && n < 200) {
				out.push_back("one");
				out.push_back("hundred");
				n -= 100;
				if (n > 0)
					out.push_back("and");
			}
			if (n >= 20 && n < 100) {
				out.push_back(tens[n / 10]);
				n %= 10;
			}
			if (n > 0 && n < 20)
				out.push_back(units[n]);
		} else {
			out.push_back(w);
		}
		w.clear();
	};
	const auto digitAt = [&](size_t i) {
		return i < text.size() && text[i] >= '0' && text[i] <= '9';
	};
	for (size_t i = 0; i < text.size(); ++i) {
		const char c = text[i];
		const bool digit = c >= '0' && c <= '9';
		const char low = c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
		if (digit || (low >= 'a' && low <= 'z')) {
			if (!w.empty() && digit != (w[0] >= '0' && w[0] <= '9'))
				flush();
			w += low;
		} else if (c != '\'') {
			flush();
			const bool dash = c == '-' && digitAt(i + 1);
			const bool longDash = text.compare(i, 3, "\xE2\x80\x93") == 0 && digitAt(i + 3);
			if (i > 0 && digitAt(i - 1) && (dash || longDash)) // "verses 4-7"
				out.push_back("to");
		}
	}
	flush();
	return out;
}

// How a word sounds, roughly: one letter per sound, 'a' for any vowels, no h or w.
std::string soundOf(std::string w)
{
	static const std::pair<const char *, const char *> all[] = {
		{"ph", "f"},    {"tion", "Sn"}, {"sion", "Sn"}, {"tian", "Sn"}, {"sian", "Sn"}, {"cian", "Sn"},
		{"lian", "ln"}, {"th", "t"},    {"ch", "k"},    {"sh", "S"},    {"ck", "k"},    {"qu", "k"},
		{"gh", "g"},    {"sc", "s"},    {"ce", "se"},   {"ci", "si"},   {"ge", "je"},   {"gi", "ji"},
		{"c", "k"},     {"q", "k"},     {"x", "ks"},    {"z", "s"},     {"y", "i"},     {"wr", "r"},
		{"kn", "n"},    {"ps", "s"}};
	for (const auto &[from, to] : all) {
		const std::string f = from;
		for (size_t at = w.find(f); at != std::string::npos; at = w.find(f, at + std::string(to).size()))
			w.replace(at, f.size(), to);
	}
	std::string out;
	for (const char c : w) {
		if (c == 'h' || c == 'w')
			continue;
		const char s = c == 'e' || c == 'i' || c == 'o' || c == 'u' ? 'a' : c;
		if (out.empty() || out.back() != s)
			out += s;
	}
	return out;
}

double soundCost(char a, char b)
{
	if (a == b)
		return 0.0;
	static const char *near[] = {"pb", "td", "kg", "fv", "sS", "mn", "jS", "jk", "sj", "lr"};
	for (const char *n : near) {
		if ((a == n[0] && b == n[1]) || (a == n[1] && b == n[0]))
			return 0.4;
	}
	return 1.0;
}

double between(const std::string &a, const std::string &b)
{
	const auto gap = [](char c) {
		return c == 'a' ? 0.35 : 0.8;
	};
	std::vector<double> row(b.size() + 1, 0.0);
	for (size_t j = 1; j <= b.size(); ++j)
		row[j] = row[j - 1] + gap(b[j - 1]);
	for (const char x : a) {
		double corner = row[0];
		row[0] += gap(x);
		for (size_t j = 1; j <= b.size(); ++j) {
			const double best = std::min(
				{corner + soundCost(x, b[j - 1]), row[j] + gap(x), row[j - 1] + gap(b[j - 1])});
			corner = row[j];
			row[j] = best;
		}
	}
	return std::min(1.0, row[b.size()] / double(std::max<size_t>({a.size(), b.size(), 3})));
}

struct Spoken {
	std::string words; // as findSpoken() knows it
	std::string sound;
	int volumes;
};

const std::vector<Spoken> &spokenBooks()
{
	static const std::vector<Spoken> all = [] {
		std::vector<Spoken> list;
		for (const BookInfo &b : books()) {
			std::string name;
			for (const char c : b.name) {
				if (c >= 'A' && c <= 'Z')
					name += char(c - 'A' + 'a');
				else if ((c >= 'a' && c <= 'z') || (c == ' ' && !name.empty()))
					name += c;
			}
			const bool numbered = b.name[0] >= '1' && b.name[0] <= '3';
			if (!list.empty() &&
			    std::any_of(list.begin(), list.end(), [&](const Spoken &s) { return s.words == name; })) {
				for (Spoken &s : list) {
					if (s.words == name)
						++s.volumes;
				}
				continue;
			}
			std::string joined;
			std::copy_if(name.begin(), name.end(), std::back_inserter(joined),
				     [](char c) { return c != ' '; });
			list.push_back({name, soundOf(joined), numbered ? 1 : 0});
		}
		// Other ways to say or hear them.
		for (const auto &[heard, book] :
		     std::initializer_list<std::pair<const char *, const char *>>{{"psalm", "psalms"},
										  {"songofsongs", "song of solomon"},
										  {"jennysays", "genesis"},
										  {"jennasis", "genesis"},
										  {"hadi", "haggai"},
										  {"habitat", "habakkuk"},
										  {"habitap", "habakkuk"},
										  {"heyguy", "haggai"},
										  {"hagee", "haggai"},
										  {"philippines", "philippians"},
										  {"girlasians", "galatians"},
										  {"malaysians", "galatians"},
										  {"collisions", "colossians"}}) {
			const auto of =
				std::find_if(list.begin(), list.end(),
					     [name = std::string(book)](const Spoken &s) { return s.words == name; });
			if (of != list.end())
				list.push_back({book, soundOf(heard), 0});
		}
		return list;
	}();
	return all;
}

const std::map<std::string, std::string> &numberWords() // and what they are written as after "chapter"
{
	static const std::map<std::string, std::string> all = [] {
		std::map<std::string, std::string> m = {{"to", "two"},    {"too", "two"},    {"for", "four"},
							{"fore", "four"}, {"won", "one"},    {"ate", "eight"},
							{"age", "eight"}, {"tree", "three"}, {"tin", "ten"},
							{"sex", "six"},   {"sicks", "six"},  {"fight", "five"},
							{"nein", "nine"}, {"tens", "ten"},   {"twelfth", "twelve"}};
		for (const char *w : {"one",     "two",     "three",     "four",     "five",     "six",      "seven",
				      "eight",   "nine",    "ten",       "eleven",   "twelve",   "thirteen", "fourteen",
				      "fifteen", "sixteen", "seventeen", "eighteen", "nineteen", "twenty",   "thirty",
				      "forty",   "fifty",   "sixty",     "seventy",  "eighty",   "ninety",   "hundred"})
			m[w] = w;
		return m;
	}();
	return all;
}

bool isNumber(const std::string &w)
{
	const auto it = numberWords().find(w);
	return it != numberWords().end() && it->second == w;
}

bool isTens(const std::string &w)
{
	return w.size() > 4 && w.compare(w.size() - 2, 2, "ty") == 0 && isNumber(w);
}

bool isUnit(const std::string &w)
{
	return oneOf(w, {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine"});
}

int valueOf(const std::vector<std::string> &w)
{
	static const std::map<std::string, int> all = {
		{"one", 1},      {"two", 2},        {"three", 3},     {"four", 4},      {"five", 5},
		{"six", 6},      {"seven", 7},      {"eight", 8},     {"nine", 9},      {"ten", 10},
		{"eleven", 11},  {"twelve", 12},    {"thirteen", 13}, {"fourteen", 14}, {"fifteen", 15},
		{"sixteen", 16}, {"seventeen", 17}, {"eighteen", 18}, {"nineteen", 19}, {"twenty", 20},
		{"thirty", 30},  {"forty", 40},     {"fifty", 50},    {"sixty", 60},    {"seventy", 70},
		{"eighty", 80},  {"ninety", 90},    {"hundred", 100}};
	int n = 0;
	for (const std::string &x : w) {
		const auto it = all.find(x);
		if (it != all.end() && !(it->second == 100 && n == 1))
			n += it->second;
		else if (it != all.end())
			n = 100;
	}
	return n;
}

class Repair {
public:
	explicit Repair(const std::string &text) : w_(wordsOf(text)) {}

	Dictated run()
	{
		for (size_t i = 0; i < w_.size();) {
			size_t next = chapterAt(i);
			if (next == 0)
				next = nameAt(i);
			if (next == 0) {
				word(i);
				next = i + 1;
			}
			i = next;
		}
		for (const std::string &x : out_)
			result_.words += (result_.words.empty() ? "" : " ") + x;
		return result_;
	}

private:
	void put(const std::string &x)
	{
		if (x != "[unk]" || out_.empty() || out_.back() != x)
			out_.push_back(x);
	}

	// A word outside a reference: only what findSpoken() may use stays.
	void word(size_t i)
	{
		here_ = i;
		const std::string &x = w_[i];
		const bool keep = isNumber(x) ||
				  oneOf(x, {"first", "second", "third", "and", "to", "through", "verse", "verses",
					    "next", "chapter"}) ||
				  std::any_of(spokenBooks().begin(), spokenBooks().end(),
					      [&](const Spoken &b) { return b.words == x; });
		put(x == "psalm" ? "psalms" : keep ? x : "[unk]");
	}

	std::string at(size_t i) const { return i < w_.size() ? w_[i] : std::string(); }

	// A number from `i`: its words, and past them. "to" and "for" count when `loose`: after "chapter" and "verse".
	size_t number(size_t i, bool loose, std::vector<std::string> &words) const
	{
		words.clear();
		size_t k = i;
		if (at(k) == "a" && at(k + 1) == "hundred")
			++k;
		while (k < w_.size() && words.size() < 5) {
			const auto it = numberWords().find(w_[k]);
			const bool real = isNumber(w_[k]);
			if (w_[k] == "and" && !words.empty() && words.back() == "hundred" && isNumber(at(k + 1))) {
				words.push_back("and");
				++k;
				continue;
			}
			if (it == numberWords().end())
				break;
			if (words.empty()) {
				if (!real && !loose)
					break;
			} else {
				std::string &last = words.back();
				// Nobody says "thirteen one": it was "thirty one".
				static const std::map<std::string, std::string> tens = {
					{"thirteen", "thirty"}, {"fourteen", "forty"},    {"fifteen", "fifty"},
					{"sixteen", "sixty"},   {"seventeen", "seventy"}, {"eighteen", "eighty"}};
				const auto ten = tens.find(last);
				if (loose && ten != tens.end() && real && isUnit(it->second) && !isNumber(at(k + 1)))
					last = ten->second;
				const bool follows = (last == "one" && w_[k] == "hundred") ||
						     ((last == "hundred" || last == "and") && real) ||
						     (isTens(last) && isUnit(it->second));
				// "twenty to about" is 22; "twenty to twenty five" is a range.
				if (!follows || (!real && isNumber(at(k + 1))))
					break;
			}
			words.push_back(it->second);
			++k;
		}
		return words.empty() ? i : k;
	}

	// The book whose name ends just before `end`, among at most three words that aren't used yet.
	const Spoken *bookBefore(size_t end, size_t from, size_t &start, double &distance) const
	{
		static const std::set<std::string> small = {"the", "of",   "in",   "to",    "book", "and", "from",
							    "go",  "that", "then", "our",   "with", "is",  "a",
							    "at",  "now",  "says", "bible", "into", "on"};
		const Spoken *best = nullptr;
		distance = 1.0;
		for (size_t n = 1; n <= 3 && n <= end - from; ++n) {
			const size_t s = end - n;
			if (oneOf(w_[s], small) || isNumber(w_[s]) || oneOf(w_[s], {"first", "second", "third"}))
				continue;
			std::string joined;
			for (size_t i = s; i < end; ++i)
				joined += w_[i];
			if (joined.size() < 3)
				continue;
			const std::string sound = soundOf(joined);
			for (const Spoken &b : spokenBooks()) {
				const double d = between(sound, b.sound) + (n > 1 ? 0.02 : 0.0);
				if (d < distance) {
					distance = d;
					best = &b;
					start = s;
				}
			}
		}
		return best;
	}

	// "Jenny says chapter one, verse one", from its first word. 0 if there is none here.
	size_t chapterAt(size_t i)
	{
		// Look ahead at most three words for "chapter" and a number.
		size_t c = i;
		while (c < w_.size() && c <= i + 3 && !isChapter(c))
			++c;
		if (c >= w_.size() || c > i + 3)
			return 0;
		size_t start = c;
		double distance = 1.0;
		const Spoken *book = c > i ? bookBefore(c, i, start, distance) : nullptr;
		if (book && distance <= kSure && start > i)
			return 0; // the words before the name first
		const bool named = book && distance <= kSure;
		if (!named && c > i)
			return 0;
		std::vector<std::string> chapter, verse;
		size_t k = number(c + 1, true, chapter);
		here_ = i;
		// A name nobody could make out, just before "chapter"?
		const bool garbled =
			!named && c > 0 &&
			!oneOf(w_[c - 1], {"and", "the", "in", "to", "then", "now", "from", "of", "same", "next",
					   "with", "at", "our", "that", "this", "read", "also", "or", "again"}) &&
			!isNumber(w_[c - 1]);
		if (named) {
			ordinal();
			put(book->words);
		}
		if (!garbled) {
			put("chapter");
			for (const std::string &x : chapter)
				put(x);
		} else {
			put("[unk]");
		}
		k = verseAfter(k, garbled, verse);
		if (garbled || (named && distance > kExact))
			result_.unnamed.push_back({valueOf(chapter), valueOf(verse)});
		return k;
	}

	// ", verse sixteen" from `k`, after the chapter's number. Where it ends.
	size_t verseAfter(size_t k, bool quiet, std::vector<std::string> &verse)
	{
		size_t v = k;
		while (v < k + 2 && oneOf(at(v), {"and", "of", "the", "from", "in", "a"}))
			++v;
		const bool said =
			oneOf(at(v), {"verse", "verses", "vers", "vs", "first", "force", "worse", "versus", "fierce",
				      "burst", "birth", "words", "worst", "furs", "fers", "was", "were"});
		const size_t end = said ? number(v + 1, true, verse) : number(k, false, verse);
		if (verse.empty())
			return k;
		if (!quiet) {
			put(at(v) == "verses" ? "verses" : "verse");
			for (const std::string &x : verse)
				put(x);
		}
		return end;
	}

	bool isChapter(size_t i) const
	{
		if (!oneOf(at(i), {"chapter", "chapters", "chap", "shepherd", "charter", "chatter", "zhapter", "after",
				   "shafter"}))
			return false;
		std::vector<std::string> n;
		const size_t end = number(i + 1, true, n);
		if (n.empty())
			return false;
		return at(i).compare(0, 4, "chap") == 0 || (oneOf(at(end), {"verse", "verses", "first"}) && i > 0);
	}

	// "First" before Corinthians is written "force" now and then.
	void ordinal()
	{
		if (out_.empty())
			return;
		static const std::map<std::string, const char *> all = {{"force", "first"},
									{"fast", "first"},
									{"firsts", "first"},
									{"seconds", "second"},
									{"sekon", "second"}};
		const auto it = here_ > 0 ? all.find(w_[here_ - 1]) : all.end();
		if (it != all.end())
			out_.back() = it->second;
	}

	// "Matthew six, verse thirty three" and "some twenty three, verse one", without "chapter".
	size_t nameAt(size_t i)
	{
		std::vector<std::string> chapter, verse;
		const size_t k = number(i + 1, false, chapter);
		if (chapter.empty() || w_[i].size() < 3 || isNumber(w_[i]))
			return 0;
		const bool said = oneOf(at(k), {"verse", "verses", "vs", "first"});
		const bool two = number(k, false, verse) > k;
		if (oneOf(w_[i], {"some", "psalm", "sam", "sum", "palm", "song", "psalms", "sams", "psalter"}) &&
		    (said || w_[i][0] == 'p')) {
			return nameAndNumbers(i, "psalms", chapter, k);
		}
		if (!said && !two)
			return 0;
		size_t start = i;
		double distance = 1.0;
		const Spoken *book = bookBefore(i + 1, i, start, distance);
		if (!book || distance > (said ? 0.2 : 0.12))
			return 0;
		return nameAndNumbers(i, book->words, chapter, k);
	}

	size_t nameAndNumbers(size_t i, const std::string &name, const std::vector<std::string> &chapter, size_t k)
	{
		here_ = i;
		ordinal();
		put(name);
		for (const std::string &x : chapter)
			put(x);
		std::vector<std::string> verse;
		return verseAfter(k, false, verse);
	}

	static constexpr double kExact = 0.16; // closer than this and the name isn't in doubt
	static constexpr double kSure = 0.26;

	std::vector<std::string> w_;
	std::vector<std::string> out_;
	size_t here_ = 0;
	Dictated result_;
};

// The same word in old and new English: "believeth" and "believes", "thee" and "you".
std::string plain(const std::string &w)
{
	static const std::map<std::string, std::string> all = {
		{"thee", "you"},   {"thou", "you"},    {"ye", "you"},      {"thy", "your"},   {"thine", "your"},
		{"hath", "has"},   {"hast", "has"},    {"have", "has"},    {"doth", "do"},    {"does", "do"},
		{"dost", "do"},    {"unto", "to"},     {"shalt", "shall"}, {"will", "shall"}, {"wilt", "shall"},
		{"art", "are"},    {"saith", "say"},   {"says", "say"},    {"said", "say"},   {"upon", "on"},
		{"mine", "my"},    {"spake", "spoke"}, {"cometh", "come"}, {"goeth", "go"},   {"whosoever", "whoever"},
		{"that", "which"}, {"who", "which"},   {"an", "a"}};
	const auto it = all.find(w);
	if (it != all.end())
		return it->second;
	const auto cut = [&](const char *end, size_t keep) {
		const std::string e = end;
		return w.size() >= keep + e.size() && w.compare(w.size() - e.size(), e.size(), e) == 0;
	};
	if (cut("eth", 3))
		return w.substr(0, w.size() - 3);
	if (cut("est", 4))
		return w.substr(0, w.size() - 3);
	if (cut("es", 4) || cut("ed", 4))
		return w.substr(0, w.size() - 2);
	if (cut("s", 4) || cut("e", 4))
		return w.substr(0, w.size() - 1);
	return w;
}

} // namespace

double soundDistance(const std::string &a, const std::string &b)
{
	return between(soundOf(a), soundOf(b));
}

Dictated readDictation(const std::string &text)
{
	return Repair(text).run();
}

QuoteIndex::QuoteIndex(const Bible &bible)
{
	for (size_t b = 0; b < bible.books.size(); ++b) {
		for (size_t c = 0; c < bible.books[b].size(); ++c) {
			for (size_t v = 0; v < bible.books[b][c].size(); ++v) {
				const uint32_t number = uint32_t(verses_.size());
				Reference ref;
				ref.book = int(b) + 1;
				ref.chapter = int(c) + 1;
				ref.verseFrom = int(v) + 1;
				verses_.push_back(ref);
				uint32_t last = 0;
				for (const std::string &w : wordsOf(bible.books[b][c][v])) {
					const uint32_t id =
						ids_.emplace(plain(w), uint32_t(ids_.size()) + 1).first->second;
					if (often_.size() <= id)
						often_.resize(id + 1, 0);
					++often_[id];
					if (last > 0 && id < 65536)
						pairs_.push_back({last << 16 | id, number});
					last = id < 65536 ? id : 0;
				}
			}
		}
	}
	std::sort(pairs_.begin(), pairs_.end());
	pairs_.erase(std::unique(pairs_.begin(), pairs_.end()), pairs_.end());
	pairs_.shrink_to_fit();
}

uint32_t QuoteIndex::idOf(const std::string &word) const
{
	const auto it = ids_.find(plain(word));
	return it == ids_.end() || it->second > 65535 ? 0 : it->second;
}

Reference QuoteIndex::find(const std::string &text, double *score) const
{
	constexpr size_t kWindow = 20;
	constexpr double kNeeded = 24.0;
	constexpr int kPairs = 4;
	constexpr size_t kTelling = 3; // words that aren't in every other verse: "shepherd", not "of"
	constexpr uint32_t kCommon = 2500;
	constexpr int kRow = 5; // or fewer, but this many words in a row: "the Lord is my shepherd"
	std::vector<std::string> w = wordsOf(text);
	if (w.size() > kWindow)
		w.erase(w.begin(), w.end() - kWindow);
	std::set<uint32_t> keys;
	for (size_t i = 1; i < w.size(); ++i) {
		const uint32_t a = idOf(w[i - 1]), b = idOf(w[i]);
		if (a > 0 && b > 0)
			keys.insert(a << 16 | b);
	}
	struct Sum {
		double score = 0.0;
		int pairs = 0;
		std::set<uint32_t> telling;
	};
	std::unordered_map<uint32_t, Sum> sums;
	for (const uint32_t key : keys) {
		const auto from = std::lower_bound(pairs_.begin(), pairs_.end(), std::make_pair(key, uint32_t(0)));
		const auto to = std::upper_bound(from, pairs_.end(), std::make_pair(key, UINT32_MAX));
		const size_t many = size_t(to - from);
		if (many == 0 || many > 1500)
			continue; // "of the" says nothing
		const double worth = std::log(double(verses_.size()) / double(many + 1));
		for (auto it = from; it != to; ++it) {
			Sum &s = sums[it->second];
			s.score += worth;
			++s.pairs;
			for (const uint32_t id : {key >> 16, key & 0xffff}) {
				if (often_[id] < kCommon)
					s.telling.insert(id);
			}
		}
	}
	// The most words in a row that this verse has too.
	const auto inARow = [&](uint32_t verse) {
		int most = 0, row = 0;
		for (size_t i = 1; i < w.size(); ++i) {
			const uint32_t a = idOf(w[i - 1]), b = idOf(w[i]);
			const bool same =
				a > 0 && b > 0 &&
				std::binary_search(pairs_.begin(), pairs_.end(), std::make_pair(a << 16 | b, verse));
			row = same ? row + 1 : 0;
			most = std::max(most, row);
		}
		return most + 1;
	};
	uint32_t best = 0;
	Sum top;
	for (const auto &[verse, s] : sums) {
		const bool better = s.score > top.score || (s.score == top.score && verse < best);
		if (better && s.telling.size() >= 2 &&
		    (s.telling.size() >= kTelling || (s.score >= kNeeded && inARow(verse) >= kRow))) {
			best = verse;
			top = s;
		}
	}
	if (score)
		*score = top.score;
	return top.score >= kNeeded && top.pairs >= kPairs ? verses_[best] : Reference();
}

} // namespace laycue::scripture
