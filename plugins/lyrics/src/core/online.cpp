#include "core/online.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace laycue::lyrics {

namespace {

bool hasWords(const OnlineSong &s)
{
	const auto blank = [](const std::string &t) {
		return std::all_of(t.begin(), t.end(),
				   [](char c) { return std::isspace(static_cast<unsigned char>(c)); });
	};
	return !s.instrumental && (s.needsWords || !blank(s.plainLyrics) || !blank(s.syncedLyrics));
}

} // namespace

std::string percentEncode(const std::string &text)
{
	static const char *hex = "0123456789ABCDEF";
	std::string encoded;
	for (unsigned char c : text) {
		if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
			encoded += char(c);
		} else {
			encoded += '%';
			encoded += hex[c >> 4];
			encoded += hex[c & 15];
		}
	}
	return encoded;
}

std::string onlineSearchUrl(const std::string &query)
{
	return "https://lrclib.net/api/search?q=" + percentEncode(query);
}

std::string ovhSuggestUrl(const std::string &query)
{
	return "https://api.lyrics.ovh/suggest/" + percentEncode(query);
}

std::string ovhLyricsUrl(const std::string &artist, const std::string &title)
{
	return "https://api.lyrics.ovh/v1/" + percentEncode(artist) + "/" + percentEncode(title);
}

std::string cleanOvhLyrics(const std::string &text)
{
	std::string out;
	std::istringstream in(text);
	std::string line;
	int blanks = 0;
	bool first = true;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (first && line.rfind("Paroles de la chanson", 0) == 0) {
			first = false;
			continue;
		}
		first = false;
		const bool blank = line.find_first_not_of(" \t") == std::string::npos;
		if (blank) {
			++blanks;
			if (blanks > 1 || out.empty())
				continue;
			out += "\n";
			continue;
		}
		blanks = 0;
		out += line + "\n";
	}
	return out;
}

std::string plainFromSynced(const std::string &synced)
{
	std::string out;
	std::istringstream in(synced);
	std::string line;
	while (std::getline(in, line)) {
		// Drop every leading "[mm:ss.xx]" mark (a line can carry several).
		size_t pos = 0;
		while (pos < line.size() && line[pos] == '[') {
			const size_t close = line.find(']', pos);
			if (close == std::string::npos)
				break;
			const std::string mark = line.substr(pos + 1, close - pos - 1);
			const bool time = !mark.empty() && std::isdigit(static_cast<unsigned char>(mark[0])) &&
					  mark.find(':') != std::string::npos;
			if (!time)
				break;
			pos = close + 1;
		}
		std::string rest = line.substr(pos);
		const size_t a = rest.find_first_not_of(" \t\r");
		rest = a == std::string::npos ? std::string() : rest.substr(a);
		out += rest + "\n";
	}
	return out;
}

Song songFromOnline(const OnlineSong &found)
{
	const bool plain = !found.plainLyrics.empty();
	return parseSongText(found.title, found.artist,
			     plain ? found.plainLyrics : plainFromSynced(found.syncedLyrics));
}

std::string cleanSongTitle(const std::string &title)
{
	std::string out;
	int depth = 0;
	for (char c : title) {
		if (c == '(' || c == '[') {
			++depth;
			continue;
		}
		if ((c == ')' || c == ']') && depth > 0) {
			--depth;
			continue;
		}
		if (depth == 0)
			out += c;
	}
	// Cut at " feat", " ft." or " - " ("Song - Live at ...").
	std::string lower;
	for (char c : out)
		lower += char(std::tolower(static_cast<unsigned char>(c)));
	size_t cut = out.size();
	for (const char *mark : {" feat", " ft.", " ft ", " - ", " | "}) {
		const size_t at = lower.find(mark);
		if (at != std::string::npos && at > 0)
			cut = std::min(cut, at);
	}
	out = out.substr(0, cut);
	const size_t a = out.find_first_not_of(" \t");
	if (a == std::string::npos)
		return title;
	return out.substr(a, out.find_last_not_of(" \t") - a + 1);
}

std::vector<OnlineSong> listResults(const std::vector<OnlineSong> &all)
{
	std::vector<OnlineSong> out;
	for (const OnlineSong &s : all) {
		if (s.title.empty())
			continue;
		OnlineSong shown = s;
		if (!hasWords(s)) {
			// No words came with the listing: they are looked for in the other source when it is picked.
			shown.needsWords = true;
			shown.instrumental = false;
		}
		out.push_back(shown);
	}
	return out;
}

// ---- Finding more ------------------------------------------------------------------------------------------------

namespace {

std::vector<std::string> wordsOf(const std::string &text)
{
	std::vector<std::string> out;
	std::string word;
	for (char c : text + " ") {
		const unsigned char u = static_cast<unsigned char>(c);
		if (std::isalnum(u) || u >= 0x80) {
			word += char(std::tolower(u));
		} else if (c != '\'' && !word.empty()) {
			out.push_back(word);
			word.clear();
		}
	}
	return out;
}

std::string join(const std::vector<std::string> &words, size_t from = 0, size_t to = std::string::npos)
{
	std::string out;
	for (size_t i = from; i < std::min(to, words.size()); ++i)
		out += (out.empty() ? "" : " ") + words[i];
	return out;
}

bool isFiller(const std::string &w)
{
	static const char *all[] = {"lyrics", "lyric", "words", "song",     "hymn", "official",
				    "video",  "audio", "live",  "download", "mp3"};
	return std::any_of(std::begin(all), std::end(all), [&](const char *f) { return w == f; });
}

std::vector<std::string> withoutFillers(const std::vector<std::string> &words)
{
	std::vector<std::string> out;
	for (const std::string &w : words) {
		if (!isFiller(w))
			out.push_back(w);
	}
	return out.empty() ? words : out;
}

std::string trimmed(const std::string &s)
{
	const size_t a = s.find_first_not_of(" \t\r");
	return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

std::string lowered(const std::string &s)
{
	std::string out;
	for (char c : s)
		out += char(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

template<typename T> void addNew(std::vector<T> &all, const T &item)
{
	if (std::find(all.begin(), all.end(), item) == all.end())
		all.push_back(item);
}

// "G", "Am7", "F#m", "C/E", "Bbsus4"
bool isChord(const std::string &w)
{
	if (w.empty() || w[0] < 'A' || w[0] > 'G')
		return false;
	size_t i = 1;
	const auto skip = [&](const char *part) {
		const std::string p = part;
		if (w.compare(i, p.size(), p) == 0) {
			i += p.size();
			return true;
		}
		return false;
	};
	(void)(skip("#") || skip("b"));
	(void)(skip("maj") || skip("min") || skip("dim") || skip("aug") || skip("m") || skip("M"));
	(void)(skip("sus") || skip("add"));
	while (i < w.size() && std::isdigit(static_cast<unsigned char>(w[i])))
		++i;
	if (i < w.size() && w[i] == '/' && i + 1 < w.size() && w[i + 1] >= 'A' && w[i + 1] <= 'G') {
		i += 2;
		(void)(skip("#") || skip("b"));
	}
	return i == w.size();
}

bool isChordLine(const std::string &line)
{
	std::istringstream in(line);
	std::string w;
	int chords = 0;
	bool clear = false; // "A" alone could be a word; "Am" or "G  C  D" could not
	while (in >> w) {
		if (w == "|" || w == "-")
			continue;
		if (!isChord(w))
			return false;
		++chords;
		clear = clear || w.size() > 1;
	}
	return chords >= 2 || (chords == 1 && clear);
}

// "[G]Way ma[D]ker" -> "Way maker". Part names such as [Chorus] stay.
std::string withoutChords(const std::string &line)
{
	std::string out;
	for (size_t i = 0; i < line.size(); ++i) {
		const size_t close = line[i] == '[' ? line.find(']', i) : std::string::npos;
		if (close != std::string::npos && isChord(line.substr(i + 1, close - i - 1)))
			i = close;
		else
			out += line[i];
	}
	return out;
}

bool isPageText(const std::string &line)
{
	const std::string l = lowered(line);
	static const char *starts[] = {
		"you might also like",
		"submit corrections",
		"writer(s):",
		"writers:",
		"songwriter",
		"source:",
		"lyrics powered",
		"lyrics licensed",
		"lyrics provided",
		"written by:",
		"translations",
		"advertisement",
		"http://",
		"https://",
		"www.",
		"get tickets",
		"share this",
		"read more",
		"produced by",
		"release date",
		"album:",
		"copyright",
		"\xC2\xA9",
		"all rights reserved",
		"print this",
		"add to playlist",
		"ccli song",
		"ccli licence",
		"ccli license",
		"see more",
	};
	for (const char *s : starts) {
		if (l.rfind(s, 0) == 0)
			return true;
	}
	// "214 Contributors", "3 Contributors", "42Embed", "Embed"
	size_t digits = 0;
	while (digits < l.size() && (std::isdigit(static_cast<unsigned char>(l[digits])) || l[digits] == '.'))
		++digits;
	const std::string rest = trimmed(l.substr(digits));
	return rest == "embed" || rest == "kembed" || rest.rfind("contributor", 0) == 0;
}

} // namespace

bool sameTitle(const std::string &a, const std::string &b)
{
	return wordsOf(cleanSongTitle(a)) == wordsOf(cleanSongTitle(b));
}

std::vector<std::string> searchUrls(const std::string &query)
{
	std::vector<std::string> urls = {onlineSearchUrl(query)};
	const std::vector<std::string> plain = withoutFillers(wordsOf(cleanSongTitle(query)));
	std::vector<std::string> all = withoutFillers(wordsOf(query));
	// "Way Maker by Sinach", "Sinach - Way Maker": which is the title isn't known for a dash, so try both.
	const std::string low = lowered(query);
	std::vector<std::pair<std::string, std::string>> pairs; // title, singer
	const size_t by = low.rfind(" by ");
	const size_t dash = query.find(" - ");
	if (by != std::string::npos && by > 0)
		pairs.push_back({query.substr(0, by), query.substr(by + 4)});
	if (dash != std::string::npos && dash > 0) {
		pairs.push_back({query.substr(0, dash), query.substr(dash + 3)});
		pairs.push_back({query.substr(dash + 3), query.substr(0, dash)});
	}
	for (const auto &[title, singer] : pairs) {
		const std::string t = join(withoutFillers(wordsOf(title)));
		const std::string s = join(withoutFillers(wordsOf(singer)));
		if (!t.empty() && !s.empty())
			addNew(urls, "https://lrclib.net/api/search?track_name=" + percentEncode(t) +
					     "&artist_name=" + percentEncode(s));
	}
	if (by != std::string::npos)
		all.erase(std::remove(all.begin(), all.end(), std::string("by")), all.end());
	if (join(all) != join(wordsOf(query)))
		addNew(urls, onlineSearchUrl(join(all)));
	if (!plain.empty() && pairs.empty())
		addNew(urls, "https://lrclib.net/api/search?track_name=" + percentEncode(join(plain)));
	return urls;
}

std::vector<std::string> looserQueries(const std::string &query)
{
	const std::vector<std::string> w = withoutFillers(wordsOf(query));
	std::vector<std::string> out;
	if (w.size() >= 3) {
		addNew(out, join(w, 0, w.size() - 1));
		addNew(out, join(w, 1));
	}
	if (w.size() >= 4)
		addNew(out, join(w, 0, 2));
	if (w.size() == 2) {
		addNew(out, w[0]);
		addNew(out, w[1]);
	}
	return out;
}

std::vector<OnlineSong> mergeResults(const std::string &query, const std::vector<OnlineSong> &all)
{
	struct Entry {
		OnlineSong song;
		std::string key;
		std::vector<std::string> words; // of the lyrics
		int score = 0;
	};
	std::vector<Entry> list;
	const std::vector<std::string> typed = withoutFillers(wordsOf(query));
	for (const OnlineSong &song : listResults(all)) {
		Entry e;
		e.song = song;
		e.key = join(wordsOf(cleanSongTitle(song.title))) + "|" + join(wordsOf(song.artist));
		if (!song.needsWords)
			e.words = wordsOf(song.plainLyrics.empty() ? plainFromSynced(song.syncedLyrics)
								   : song.plainLyrics);
		const std::vector<std::string> title = wordsOf(cleanSongTitle(song.title));
		const std::vector<std::string> singer = wordsOf(song.artist);
		int inTitle = 0, found = 0;
		for (const std::string &w : typed) {
			const bool t = std::find(title.begin(), title.end(), w) != title.end();
			inTitle += t;
			found += t || std::find(singer.begin(), singer.end(), w) != singer.end();
		}
		e.score = 100 * found - 10 * int(title.size() - std::min(title.size(), size_t(inTitle)));
		if (!title.empty() && size_t(inTitle) == title.size())
			e.score += 60; // the whole title was typed
		if (!song.needsWords)
			e.score += 25;
		list.push_back(e);
	}
	std::vector<Entry> kept;
	for (const Entry &e : list) {
		const bool repeat = std::any_of(list.begin(), list.end(), [&](const Entry &o) {
			if (&o == &e || o.key != e.key)
				return false;
			if (o.song.needsWords != e.song.needsWords)
				return e.song.needsWords; // another listing of it has the words
			return o.words == e.words && &o < &e;
		});
		if (!repeat)
			kept.push_back(e);
	}
	std::stable_sort(kept.begin(), kept.end(), [](const Entry &a, const Entry &b) { return a.score > b.score; });
	std::vector<OnlineSong> out;
	for (const Entry &e : kept)
		out.push_back(e.song);
	return out;
}

std::string cleanPastedWords(const std::string &text)
{
	std::string out;
	std::istringstream in(text);
	std::string raw;
	bool first = true, blank = true;
	while (std::getline(in, raw)) {
		std::string line = trimmed(raw);
		if (!line.empty() && (isChordLine(line) || isPageText(line)))
			continue;
		line = trimmed(withoutChords(line));
		const std::string l = lowered(line);
		// The page's heading: "Way Maker Lyrics".
		if (first && l.size() > 7 && l.compare(l.size() - 7, 7, " lyrics") == 0)
			continue;
		if (line.empty()) {
			if (!blank)
				out += "\n";
			blank = true;
			continue;
		}
		first = false;
		blank = false;
		out += line + "\n";
	}
	while (out.size() > 1 && out[out.size() - 1] == '\n' && out[out.size() - 2] == '\n')
		out.pop_back();
	return out;
}

bool looksLikeLyrics(const std::string &text)
{
	if (text.size() > 20000)
		return false;
	std::istringstream in(cleanPastedWords(text));
	std::string line;
	size_t lines = 0, letters = 0, code = 0;
	while (std::getline(in, line)) {
		if (line.empty())
			continue;
		++lines;
		letters += line.size();
		code += line.find_first_of("{}<>=\t") != std::string::npos || line.find("://") != std::string::npos;
	}
	return lines >= 4 && letters / lines <= 70 && code * 5 < lines;
}

} // namespace laycue::lyrics
