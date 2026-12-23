#include "check.hpp"
#include "core/clock-core.hpp"
#include "core/clock-settings.hpp"

using namespace laycue::clock;

TEST_CASE("clock: a countdown counts down, pauses and finishes")
{
	Timer t;
	t.configure(Mode::Countdown, 300.0);
	CHECK(!t.running());
	CHECK(t.read(0.0).seconds > 299.9 && t.read(0.0).seconds <= 300.0); // idle shows the full time
	t.start(100.0);
	CHECK(t.running());
	const Reading r = t.read(160.0);
	CHECK(r.seconds > 239.9 && r.seconds < 240.1);
	CHECK(!r.finished);
	t.pause(160.0);
	CHECK(t.read(500.0).seconds > 239.9 && t.read(500.0).seconds < 240.1); // paused: time stands still
	t.start(600.0);
	CHECK(t.read(630.0).seconds > 209.9 && t.read(630.0).seconds < 210.1);
	const Reading end = t.read(600.0 + 241.0);
	CHECK(end.finished);
	CHECK(end.level == Level::Over);
	CHECK_EQ(end.seconds, 0.0); // without overtime it stays at zero
	CHECK(end.fraction >= 1.0);
}

TEST_CASE("clock: overtime keeps counting after zero, and the warning level appears near the end")
{
	Timer t;
	t.configure(Mode::Countdown, 120.0);
	t.setWarning(30.0);
	t.setOvertime(true);
	t.start(0.0);
	CHECK(t.read(10.0).level == Level::Normal);
	CHECK(t.read(95.0).level == Level::Warning);
	const Reading over = t.read(132.0);
	CHECK(over.overtime);
	CHECK(over.finished);
	CHECK(over.seconds > 11.9 && over.seconds < 12.1);
	CHECK(over.level == Level::Over);
}

TEST_CASE("clock: when the time is up it says something, unless told otherwise")
{
	ClockSettings s;
	CHECK_EQ(s.atEnd, int(AtEnd::Message));
	CHECK_EQ(s.endText, std::string("Service is live"));
	s.atEnd = 9;
	s.endText = std::string(300, 'x');
	sanitize(s);
	CHECK_EQ(s.atEnd, int(AtEnd::Stay));
	CHECK_EQ(int(s.endText.size()), 80);
	ClockSettings other = s;
	other.endText = "We are live";
	CHECK(!(other == s));
}

TEST_CASE("clock: a count up, reset and adjust")
{
	Timer t;
	t.configure(Mode::CountUp, 0.0);
	t.start(10.0);
	CHECK(t.read(70.0).seconds > 59.9 && t.read(70.0).seconds < 60.1);
	t.adjust(30.0, 70.0);
	CHECK(t.read(70.0).seconds > 89.9 && t.read(70.0).seconds < 90.1);
	t.adjust(-500.0, 70.0); // never below zero
	CHECK(t.read(70.0).seconds < 0.1);
	t.reset();
	CHECK(!t.running());
	CHECK(t.read(200.0).seconds < 0.1);

	Timer c;
	c.configure(Mode::Countdown, 300.0);
	c.start(0.0);
	c.adjust(60.0, 10.0); // one more minute
	CHECK(c.read(10.0).seconds > 349.9 && c.read(10.0).seconds < 350.1);
	c.adjust(-1000.0, 10.0); // cannot go negative
	CHECK(c.duration() >= 0.0);
}

TEST_CASE("clock: times are printed the way a person reads them")
{
	CHECK_EQ(formatTime(300.0, true), std::string("05:00"));
	CHECK_EQ(formatTime(299.2, true), std::string("05:00")); // a countdown rounds up: zero only at zero
	CHECK_EQ(formatTime(0.4, true), std::string("00:01"));
	CHECK_EQ(formatTime(0.0, true), std::string("00:00"));
	CHECK_EQ(formatTime(59.9, false), std::string("00:59")); // a count up rounds down
	CHECK_EQ(formatTime(3725.0, false), std::string("1:02:05"));
	CHECK_EQ(formatTime(65.0, false, true), std::string("0:01:05"));
	CHECK_EQ(formatTime(-5.0, true), std::string("00:00"));
}

TEST_CASE("clock: durations and times of day are read from what is typed")
{
	double s = 0.0;
	CHECK(parseDuration("5", s) && s == 300.0);
	CHECK(parseDuration("5:30", s) && s == 330.0);
	CHECK(parseDuration(" 1:30:00 ", s) && s == 5400.0);
	CHECK(parseDuration("90s", s) && s == 90.0);
	CHECK(parseDuration("10 min", s) && s == 600.0);
	CHECK(parseDuration("2h", s) && s == 7200.0);
	CHECK(!parseDuration("", s));
	CHECK(!parseDuration("abc", s));
	CHECK(!parseDuration("5:75", s));
	CHECK(!parseDuration("5:", s));
	CHECK(!parseDuration("-5", s));
	CHECK(!parseDuration("999999", s));

	int t = 0;
	CHECK(parseTimeOfDay("10:30", t) && t == 10 * 3600 + 30 * 60);
	CHECK(parseTimeOfDay("9", t) && t == 9 * 3600);
	CHECK(parseTimeOfDay("9:05 pm", t) && t == 21 * 3600 + 5 * 60);
	CHECK(parseTimeOfDay("12:00 am", t) && t == 0);
	CHECK(parseTimeOfDay("12:15pm", t) && t == 12 * 3600 + 15 * 60);
	CHECK(parseTimeOfDay("21:00", t) && t == 21 * 3600);
	CHECK(!parseTimeOfDay("24:00", t));
	CHECK(!parseTimeOfDay("13 pm", t));
	CHECK(!parseTimeOfDay("ten", t));
	CHECK(!parseTimeOfDay("10:60", t));
}

TEST_CASE("clock: counting down to a time of day goes to tomorrow when it has passed")
{
	CHECK_EQ(secondsUntilTimeOfDay(9 * 3600, 10 * 3600), 3600.0);
	CHECK_EQ(secondsUntilTimeOfDay(10 * 3600, 10 * 3600), 0.0);
	CHECK_EQ(secondsUntilTimeOfDay(10 * 3600 + 1, 10 * 3600), 86399.0);
	CHECK_EQ(secondsUntilTimeOfDay(23 * 3600, 1 * 3600), 2.0 * 3600.0); // across midnight
}

TEST_CASE("clock: times of day are shown and shifted for people")
{
	using namespace laycue::clock;
	CHECK_EQ(formatTimeOfDay(17 * 3600), std::string("5:00 PM"));
	CHECK_EQ(formatTimeOfDay(0), std::string("12:00 AM"));
	CHECK_EQ(formatTimeOfDay(12 * 3600 + 5 * 60), std::string("12:05 PM"));
	CHECK_EQ(formatTimeOfDay(9 * 3600 + 30 * 60), std::string("9:30 AM"));
	CHECK_EQ(formatTimeOfDay24(17 * 3600 + 5 * 60), std::string("17:05"));
	// What is saved reads back to the same time.
	int back = 0;
	CHECK(parseTimeOfDay(formatTimeOfDay24(21 * 3600 + 45 * 60), back));
	CHECK_EQ(back, 21 * 3600 + 45 * 60);
	CHECK(parseTimeOfDay(formatTimeOfDay(21 * 3600 + 45 * 60), back)); // "9:45 PM" too
	CHECK_EQ(back, 21 * 3600 + 45 * 60);
	CHECK_EQ(shiftTimeOfDay(23 * 3600 + 58 * 60, 300), 3 * 60);
	CHECK_EQ(shiftTimeOfDay(120, -300), 86400 - 180);
}

TEST_CASE("clock: a wait is described in plain words")
{
	using namespace laycue::clock;
	CHECK_EQ(describeWait(20), std::string("under 1 min"));
	CHECK_EQ(describeWait(60), std::string("1 min"));
	CHECK_EQ(describeWait(42 * 60 + 10), std::string("42 min"));
	CHECK_EQ(describeWait(3600), std::string("1 h"));
	CHECK_EQ(describeWait(3600 + 5 * 60), std::string("1 h 05 min"));
	CHECK_EQ(describeWait(5 * 3600 + 20 * 60), std::string("5 h 20 min"));
	CHECK_EQ(describeWait(-4), std::string("under 1 min"));
}

TEST_CASE("clock: it steps aside for a logo, and stays put when nothing is in the way")
{
	const Box logo{1670, 65, 160, 160};
	const Box digits{1600, 64, 210, 120};
	const Box moved = keepClear(digits, {logo}, 1920, 1080, 20);
	CHECK_EQ(moved.y, 64.0); // beside it, on the same line
	CHECK_EQ(moved.x, 1670.0 - 20 - 210);
	const Box words{1230, 64, 580, 120}; // "Service is live" is wider
	CHECK_EQ(keepClear(words, {logo}, 1920, 1080, 20).x, 1670.0 - 20 - 580);
	const Box free{100, 64, 210, 120};
	CHECK_EQ(keepClear(free, {logo}, 1920, 1080, 20).x, 100.0);
	const Box wide{100, 64, 1700, 120}; // no room beside it: below
	CHECK_EQ(keepClear(wide, {logo}, 1920, 1080, 20).y, 245.0);
	const Box huge{0, 0, 1920, 1080}; // nowhere to go
	CHECK_EQ(keepClear(huge, {logo}, 1920, 1080, 20).y, 0.0);
	// Two logos next to each other: past both.
	CHECK_EQ(keepClear(digits, {logo, {1480, 65, 160, 160}}, 1920, 1080, 20).x, 1480.0 - 20 - 210);
}

TEST_CASE("clock: the message at zero has its moment and then leaves")
{
	CHECK_EQ(messageOpacity(0.0), 1.0);
	CHECK_EQ(messageOpacity(kMessageSeconds), 1.0);
	CHECK(messageOpacity(kMessageSeconds + 0.3) > 0.0 && messageOpacity(kMessageSeconds + 0.3) < 1.0);
	CHECK_EQ(messageOpacity(3600.0), 0.0);
}
