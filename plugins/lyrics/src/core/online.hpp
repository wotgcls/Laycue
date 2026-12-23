// Songs found online (LRCLIB, a free community lyrics site the owner chose): the address to ask, and turning an
// answer into a Laycue song. The network and JSON parts live in store/online-search. Pure C++17, tested.
#pragma once

#include "core/song.hpp"

#include <string>
#include <vector>

namespace laycue::lyrics {

enum class OnlineSource { Lrclib = 0, LyricsOvh = 1 };

struct OnlineSong {
	OnlineSource source = OnlineSource::Lrclib;
	bool needsWords = false; // lyrics.ovh lists songs first; the words are fetched when one is picked
	long long id = 0;
	std::string title;
	std::string artist;
	std::string album;
	int durationSeconds = 0;
	bool instrumental = false;
	std::string plainLyrics;
	std::string syncedLyrics; // "[00:12.34] line" form, used when there are no plain lyrics
};

// Text written safely into a web address ("&" -> "%26").
std::string percentEncode(const std::string &text);

// https://lrclib.net/api/search?q=... with the query written safely into the address.
std::string onlineSearchUrl(const std::string &query);

// The second source, lyrics.ovh: its song list for a name, and the words of one song.
std::string ovhSuggestUrl(const std::string &query);
std::string ovhLyricsUrl(const std::string &artist, const std::string &title);

// lyrics.ovh words without its French heading line ("Paroles de la chanson ... par ..."), Windows line ends,
// or runs of blank lines.
std::string cleanOvhLyrics(const std::string &text);

// "[00:12.34] Amazing grace" -> "Amazing grace"; lines that were only a time mark become blank.
std::string plainFromSynced(const std::string &synced);

// The words as Laycue parts (blank lines between verses become parts). Title and artist come along.
Song songFromOnline(const OnlineSong &found);

// A song title without the parts sites spell differently: "(Live)", "[Official Video]", "feat. Someone", " - Live at
// ...". "Way Maker (Live) [feat. X]" -> "Way Maker".
std::string cleanSongTitle(const std::string &title);

// Everything a search found, none left out: a song listed without words is marked so its words are looked for in
// the other source when it is picked.
std::vector<OnlineSong> listResults(const std::vector<OnlineSong> &all);

// The ways of asking for a song, best first, none twice: as typed, without filler words and marks ("lyrics", "song by",
// "(live)"), and by title and singer when "by" or a dash says which is which.
std::vector<std::string> searchUrls(const std::string &query);

// When none of those found anything: shorter forms, for a word too many or one spelled wrong.
std::vector<std::string> looserQueries(const std::string &query);

// One list out of several answers: the same words only once, a listing without words only when no other has them, and
// the closest to what was typed first.
std::vector<OnlineSong> mergeResults(const std::string &query, const std::vector<OnlineSong> &all);

// Do two titles name the same song? "Way Maker (Live)" and "way maker" do.
bool sameTitle(const std::string &a, const std::string &b);

// Words copied from a web page, without what the page adds: "You might also like", "12 Contributors", chords, adverts,
// addresses.
std::string cleanPastedWords(const std::string &text);

// Could the clipboard hold a song's words? Several short lines, not an address or a paragraph.
bool looksLikeLyrics(const std::string &text);

} // namespace laycue::lyrics
