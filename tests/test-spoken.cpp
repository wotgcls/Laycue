#include "check.hpp"

#include "core/bible.hpp"
#include "core/spoken.hpp"

#include <fstream>
#include <sstream>

using namespace laycue::scripture;

namespace {

const Bible &kjv()
{
	static const Bible bible = [] {
		std::ifstream in(std::string(LAYCUE_PLUGINS_DIR) + "/scripture/data/bibles/kjv.xml", std::ios::binary);
		std::stringstream text;
		text << in.rdbuf();
		Bible b;
		std::string error;
		parseBible(text.str(), b, error);
		return b;
	}();
	return bible;
}

std::string heard(const std::string &words, Reference last = Reference())
{
	std::string out;
	for (const Heard &h : findSpoken(words, kjv(), last))
		out += (out.empty() ? "" : ", ") + referenceLabel(h.ref);
	return out;
}

Reference at(const std::string &text)
{
	Reference r;
	parseReference(text, r);
	return r;
}

std::string shown(const Suggestions &s)
{
	std::string out;
	for (const Reference &r : s.list())
		out += (out.empty() ? "" : ", ") + referenceLabel(r);
	return out;
}

} // namespace

TEST_CASE("spoken: references as pastors say them")
{
	CHECK_EQ(heard("[unk] to john chapter three verse sixteen"), std::string("John 3:16"));
	CHECK_EQ(heard("[unk] romans eight twenty eight [unk]"), std::string("Romans 8:28"));
	CHECK_EQ(heard("first corinthians chapter thirteen verses four to seven"), std::string("1 Corinthians 13:4-7"));
	CHECK_EQ(heard("[unk] psalm twenty three"), std::string("Psalms 23"));
	CHECK_EQ(heard("psalm one hundred and nineteen verse one hundred and five"), std::string("Psalms 119:105"));
	CHECK_EQ(heard("psalm one nineteen verse eleven"), std::string("Psalms 119:11"));
	CHECK_EQ(heard("psalm one twenty one"), std::string("Psalms 121"));
	CHECK_EQ(heard("second timothy chapter one verse seven [unk]"), std::string("2 Timothy 1:7"));
	CHECK_EQ(heard("isaiah forty verse thirty one"), std::string("Isaiah 40:31"));
	CHECK_EQ(heard("ephesians chapter two verse eight and nine"), std::string("Ephesians 2:8-9"));
	CHECK_EQ(heard("romans [unk] chapter eight [unk] verse one"), std::string("Romans 8:1"));
	CHECK_EQ(heard("song of solomon chapter two verse four"), std::string("Song of Solomon 2:4"));
	CHECK_EQ(heard("first john chapter one verse nine"), std::string("1 John 1:9"));
	CHECK_EQ(heard("jude verse twenty four"), std::string("Jude 1:24"));
	CHECK_EQ(heard("john three sixteen [unk] romans five eight"), std::string("John 3:16, Romans 5:8"));
}

TEST_CASE("spoken: what the recogniser gets wrong is repaired against the Bible")
{
	CHECK_EQ(heard("[unk] two john chapter three verse sixteen"), std::string("John 3:16")); // "to John"
	CHECK_EQ(heard("first corinthians chapter thirteen verses forty seven"), std::string("1 Corinthians 13:4-7"));
	CHECK_EQ(heard("luke hebrews eleven one"), std::string("Hebrews 11:1")); // "look at Hebrews"
	CHECK_EQ(heard("[unk] song twenty three"), std::string("Psalms 23"));
	CHECK_EQ(heard("nehemiah forty verse thirty one"), std::string("Isaiah 40:31"));
	CHECK_EQ(heard("philippines chapter four verse thirteen"), std::string("Philippians 4:13"));
	CHECK_EQ(heard("first so lonely and chapter five verse sixteen"), std::string("1 Thessalonians 5:16"));
	CHECK_EQ(heard("back cook chapter two verse two"), std::string("Habakkuk 2:2"));
	CHECK_EQ(heard("john chapter to verse five"), std::string("John 2:5"));
	CHECK_EQ(heard("mark chapter ninety"), std::string("")); // there is no such chapter
	CHECK_EQ(heard("first corinthians chapter thirty verse four"), std::string("1 Corinthians 13:4")); // thirteen
	CHECK_EQ(heard("john chapter three verse ninety"), std::string("John 3"));
	// Which one? The operator picks. Only one of them has the verse here.
	CHECK_EQ(heard("corinthians chapter five verse seventeen"), std::string("2 Corinthians 5:17, 1 Corinthians 5"));
}

TEST_CASE("spoken: ordinary talk suggests nothing")
{
	CHECK_EQ(heard("mark [unk] | [unk]"), std::string(""));
	CHECK_EQ(heard("[unk] job and john [unk] two [unk]"), std::string(""));
	CHECK_EQ(heard("mark two of [unk]"), std::string(""));
	CHECK_EQ(heard("john one two three"), std::string("John 1:2")); // a number and a number is a reference
	CHECK_EQ(heard("[unk] one song"), std::string(""));
	CHECK_EQ(heard("guy two"), std::string("")); // a sound-alike needs "chapter"
	CHECK_EQ(heard("one song two"), std::string(""));
	CHECK_EQ(heard("verse seventeen"), std::string("")); // of what?
	CHECK_EQ(heard("chapter four"), std::string(""));
	CHECK_EQ(heard(""), std::string(""));
	CHECK(findSpoken("john three sixteen", Bible()).empty());
}

TEST_CASE("spoken: carrying on from the last verse")
{
	const Reference last = at("John 3:16");
	CHECK_EQ(heard("verse seventeen", last), std::string("John 3:17"));
	CHECK_EQ(heard("[unk] next verse", last), std::string("John 3:17"));
	CHECK_EQ(heard("chapter four verse two", last), std::string("John 4:2"));
	CHECK_EQ(heard("romans eight verse one [unk] verse two"), std::string("Romans 8:1, Romans 8:2"));
	CHECK_EQ(heard("verse ninety", last), std::string(""));
}

TEST_CASE("spoken: suggestions wait for the whole reference, and don't repeat")
{
	Suggestions s;
	CHECK(!s.partial("romans", kjv(), 0.0));
	CHECK(!s.partial("romans eight", kjv(), 0.2));
	CHECK(!s.partial("romans eight twenty", kjv(), 0.4));
	CHECK(!s.partial("romans eight twenty eight", kjv(), 0.6));
	CHECK(s.partial("romans eight twenty eight [unk]", kjv(), 0.8)); // while the pastor keeps talking
	CHECK_EQ(shown(s), std::string("Romans 8:28"));
	CHECK(!s.partial("romans eight twenty eight [unk]", kjv(), 1.0));
	CHECK(!s.final("romans eight twenty eight [unk]", kjv(), 1.2));

	// The words stand still: it is the whole reference, though the sentence hasn't ended.
	CHECK(!s.partial("next verse", kjv(), 2.0) || s.list().size() == 2);
	CHECK(s.partial("next verse", kjv(), 2.8) || s.list().size() == 2);
	s.partial("next verse", kjv(), 3.0);
	s.final("next verse", kjv(), 3.2);
	CHECK_EQ(shown(s), std::string("Romans 8:29, Romans 8:28")); // once, not 29, 30, 31

	s.final("john chapter three", kjv(), 5.0);
	CHECK_EQ(shown(s), std::string("John 3, Romans 8:29, Romans 8:28"));
	s.final("verse sixteen", kjv(), 7.0);
	CHECK_EQ(shown(s), std::string("John 3:16, Romans 8:29, Romans 8:28"));
	s.final("verse sixteen to eighteen", kjv(), 9.0);
	CHECK_EQ(shown(s), std::string("John 3:16-18, Romans 8:29, Romans 8:28"));
	s.remove(at("Romans 8:29"));
	CHECK_EQ(shown(s), std::string("John 3:16-18, Romans 8:28"));
	s.setLast(at("Genesis 1:1")); // shown by hand
	s.final("verse three", kjv(), 11.0);
	CHECK_EQ(shown(s), std::string("Genesis 1:3, John 3:16-18, Romans 8:28"));
	s.clear();
	CHECK(s.list().empty());

	// Heard better a moment later: the first guess goes away.
	CHECK(s.partial("matthew six thirty [unk]", kjv(), 20.0));
	CHECK(s.final("matthew six thirty three", kjv(), 21.0));
	CHECK_EQ(shown(s), std::string("Matthew 6:33"));
	CHECK(!s.partial("psalm one hundred and", kjv(), 22.0));
}

TEST_CASE("spoken: the listening list is safe JSON and has every number word")
{
	const std::string json = listenPhrases();
	CHECK(json.front() == '[' && json.back() == ']');
	CHECK(json.find("\"habakkuk\"") == std::string::npos); // not in the recogniser's dictionary
	for (const char *w : {"\"john\"", "\"verse\"", "\"hundred\"", "\"[unk]\"", "\"seventeen\""})
		CHECK(json.find(w) != std::string::npos);
}
