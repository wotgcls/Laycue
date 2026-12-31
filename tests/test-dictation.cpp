#include "check.hpp"

#include "core/bible.hpp"
#include "core/dictation.hpp"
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

std::string heard(const std::string &text)
{
	std::string out;
	for (const Heard &h : findSpoken(readDictation(text).words, kjv()))
		out += (out.empty() ? "" : ", ") + referenceLabel(h.ref);
	return out;
}

std::string shown(const Suggestions &s)
{
	std::string out;
	for (const Reference &r : s.list())
		out += (out.empty() ? "" : ", ") + referenceLabel(r);
	return out;
}

std::string quote(const std::string &text)
{
	static const QuoteIndex index(kjv());
	return referenceLabel(index.find(text));
}

} // namespace

TEST_CASE("dictation: references as they are written down")
{
	CHECK_EQ(heard("Turn with me to the Gospel of John Chapter three, verse sixteen, and when you get there"),
		 std::string("John 3:16"));
	CHECK_EQ(heard("First Corinthians chapter 13, verses 4 to 7."), std::string("1 Corinthians 13:4-7"));
	CHECK_EQ(heard("Turn to John 3:16, and when you get there"), std::string("John 3:16"));
	CHECK_EQ(heard("1 Corinthians 13, verses 4-7. That is what love looks like."),
		 std::string("1 Corinthians 13:4-7"));
	CHECK_EQ(heard("John 316 says it"), std::string("John 3:16"));
	CHECK_EQ(heard("Romans 8:28\xE2\x80\x93"
		       "30"),
		 std::string("Romans 8:28-30"));
	CHECK_EQ(heard("The Bible says in habitat chapter 2, verse 2, write the vision"), std::string("Habakkuk 2:2"));
	CHECK_EQ(heard("John chapter 3, verse 16: «and when you did their say, amen.»"), std::string("John 3:16"));
	CHECK_EQ(heard("Psalm 119 verse 105"), std::string("Psalms 119:105"));
	CHECK_EQ(heard("Matthew six thirty three is one of my favourite scriptures"), std::string("Matthew 6:33"));
	CHECK_EQ(heard("Let us read from some twenty three verse one together"), std::string("Psalms 23:1"));
}

TEST_CASE("dictation: Bible names written the way they sound")
{
	CHECK_EQ(heard("Jenny says Chapter one verse one is where it all began"), std::string("Genesis 1:1"));
	CHECK_EQ(heard("Open to colossum's chapter three, first two and set your mind"), std::string("Colossians 3:2"));
	CHECK_EQ(heard("Now go to Philippines Chapter four, verse thirteen, please"), std::string("Philippians 4:13"));
	CHECK_EQ(heard("In Izaiah Chapter forty, verse thirty one"), std::string("Isaiah 40:31"));
	CHECK_EQ(heard("In Esay chapter forty verse thirteen one. The prophet"), std::string("Isaiah 40:31"));
	CHECK_EQ(heard("in Galachians chapter five, verse twenty to about the fruit"), std::string("Galatians 5:22"));
	CHECK_EQ(heard("first corntians chapter thirteen verses four to seven"), std::string("1 Corinthians 13:4-7"));
	CHECK(soundDistance("izaiah", "isaiah") < 0.05);
	CHECK(soundDistance("romans", "leviticus") > 0.4);
}

TEST_CASE("dictation: a name it can't make out is left to the other ear")
{
	const Dictated d = readDictation("Second Zebulon chapter one verse seven. God has not");
	CHECK(findSpoken(d.words, kjv()).empty());
	CHECK(d.unnamed.size() == 1 && d.unnamed[0].chapter == 1 && d.unnamed[0].verse == 7);
	// And not taken for a chapter of the book before it.
	Reference last;
	parseReference("Romans 8:28", last);
	CHECK(findSpoken(d.words, kjv(), last).empty());
	CHECK_EQ(
		referenceLabel(findSpoken(readDictation("and in chapter nine verse one").words, kjv(), last).at(0).ref),
		std::string("Romans 9:1"));

	Suggestions s;
	s.final("second timothy chapter one verse seventy girl", kjv(), 1.0); // heard the book, not the verse
	CHECK_EQ(shown(s), std::string("2 Timothy 1"));
	CHECK(s.unnamed(1, 7, kjv(), 2.0));
	CHECK_EQ(shown(s), std::string("2 Timothy 1:7"));
	CHECK(!s.unnamed(1, 7, kjv(), 2.5)); // the same words, said once
}

TEST_CASE("dictation: ordinary talk suggests nothing")
{
	CHECK_EQ(heard("I remember when Mark, one of our elders, told me about his job and his two sons"),
		 std::string());
	CHECK_EQ(heard("There are three things I want to share with you today, and the first one is about faith"),
		 std::string());
	CHECK_EQ(heard("Please greet two people beside you"), std::string());
	CHECK_EQ(heard("This is a new chapter for all of us"), std::string());
	CHECK_EQ(heard("some twenty three people came forward"), std::string());
	CHECK_EQ(heard(""), std::string());
	CHECK_EQ(quote("I remember when Mark, one of our elders, told me about his job and how he waited for years"),
		 std::string());
	CHECK_EQ(quote("Good morning church, it is good to see all of you here today, please be seated"),
		 std::string());
	CHECK_EQ(quote("The Lord is good"), std::string()); // said every Sunday
	CHECK_EQ(quote(""), std::string());
}

TEST_CASE("dictation: a verse that is quoted without its reference")
{
	CHECK_EQ(quote("For God so loved the world, but he gave his only begotten son that hissoever believeth in him"),
		 std::string("John 3:16"));
	CHECK_EQ(quote("the Lord is my shepherd, and shall not want."), std::string("Psalms 23:1"));
	CHECK_EQ(quote("the Lord is my shepherd, and shall not want. He meted me to lie down in green pastures"),
		 std::string("Psalms 23:2")); // reading on
	CHECK_EQ(quote("I can do all things through Christ who strengthens me"), std::string("Philippians 4:13"));
	CHECK_EQ(quote("and he says trust in the Lord with all your heart and lean not to your own understanding"),
		 std::string("Proverbs 3:5"));
	CHECK(!QuoteIndex(Bible()).find("for god so loved the world").valid());
}

TEST_CASE("dictation: what two ears agree on pushes out the other guesses")
{
	Suggestions s;
	s.final("micah chapter one verse two", kjv(), 0.8);
	s.final("john chapter three verse sixteen", kjv(), 1.2);
	CHECK_EQ(shown(s), std::string("John 3:16, Micah 1:2"));
	// Dictation hears better: what is quite different makes way, what is nearly the same stays to pick from.
	s.final("job chapter three verse sixteen", kjv(), 2.0, Suggestions::Words);
	CHECK_EQ(shown(s), std::string("Job 3:16, John 3:16"));
	s.final("leviticus nine", kjv(), 2.5);
	CHECK_EQ(shown(s), std::string("Job 3:16, John 3:16"));
	Reference john;
	parseReference("John 3:16", john);
	CHECK(s.quoted(john, 4.0));
	CHECK_EQ(shown(s), std::string("John 3:16"));
	CHECK(!s.quoted(john, 5.0)); // still being quoted
	s.remove(john);              // shown on screen
	CHECK(!s.quoted(john, 6.0));
	CHECK_EQ(shown(s), std::string());

	// Only "Corinthians" was heard: both stay, for the operator to pick from.
	Suggestions two;
	two.final("corinthians chapter five verse eight", kjv(), 1.0);
	two.final("corinthians chapter five verse eight", kjv(), 1.5, Suggestions::Words);
	CHECK_EQ(two.list().size(), size_t(2));

	// One ear has the verses already: the other's bare chapter adds nothing.
	Suggestions full;
	full.final("first corinthians chapter thirteen verses four to seven", kjv(), 1.0);
	full.final("first corinthians chapter thirteen", kjv(), 2.0, Suggestions::Words);
	CHECK_EQ(shown(full), std::string("1 Corinthians 13:4-7"));

	// "Next verse" is one verse on for each ear, not two.
	Suggestions next;
	next.final("john chapter three verse sixteen", kjv(), 1.0);
	next.final("john chapter three verse sixteen", kjv(), 1.5, Suggestions::Words);
	next.final("next verse", kjv(), 20.0);
	next.final("next verse", kjv(), 21.0, Suggestions::Words);
	CHECK_EQ(shown(next), std::string("John 3:17, John 3:16"));
}
