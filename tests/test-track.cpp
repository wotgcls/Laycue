#include "check.hpp"
#include "core/subject-track.hpp"

#include <cmath>
#include <cstdlib>
#include <algorithm>

using namespace laycue;

namespace {

constexpr int W = 320, H = 180;

// A stage: a textured wall, and a speaker (a head on a darker body) standing at `at`.
struct Stage {
	unsigned seed = 1;
	int noise = 3;
	std::vector<uint8_t> draw(double at, int hand = 0)
	{
		std::vector<uint8_t> p(size_t(W * H));
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				seed = seed * 1103515245u + 12345u;
				int v = 60 + ((x / 20 + y / 30) % 3) * 12 +
					int((seed >> 16) % unsigned(2 * noise + 1)) - noise;
				const double dx = x - at * W;
				if (y > 70 && y < 165 && std::abs(dx) < 16)
					v = 25;
				if (std::hypot(dx, y - 58.0) < 11)
					v = 170;
				if (hand && y > 90 && y < 110 && dx > 16 && dx < 16 + hand)
					v = 170;
				p[size_t(y * W + x)] = uint8_t(v);
			}
		}
		return p;
	}
};

} // namespace

TEST_CASE("tracking: follows a speaker who walks across the stage")
{
	Stage stage;
	SubjectFinder finder;
	finder.reset(0.5);
	double at = 0.5;
	for (int i = 0; i < 24; ++i) { // walks right for three seconds
		at += 0.012;
		finder.feed(stage.draw(at), W, H);
	}
	CHECK(finder.sure());
	CHECK(std::abs(finder.x() - at) < 0.06);
	for (int i = 0; i < 48; ++i) { // and back past the middle
		at -= 0.012;
		finder.feed(stage.draw(at), W, H);
	}
	CHECK(std::abs(finder.x() - at) < 0.06);
}

TEST_CASE("tracking: finds a speaker who starts away from the middle")
{
	Stage stage;
	SubjectFinder finder;
	finder.reset(0.5);
	for (int i = 0; i < 30; ++i)
		finder.feed(stage.draw(0.15 + 0.01 * std::sin(i * 0.9), (i % 3) * 8), W, H);
	CHECK(std::abs(finder.x() - 0.15) < 0.06);
}

TEST_CASE("tracking: a speaker standing still is held, and noise moves nothing")
{
	Stage stage;
	SubjectFinder finder;
	finder.reset(0.5);
	double at = 0.5;
	for (int i = 0; i < 15; ++i)
		finder.feed(stage.draw(at += 0.012), W, H);
	const double before = finder.x();
	for (int i = 0; i < 80; ++i)
		finder.feed(stage.draw(at), W, H);
	CHECK(finder.sure());
	CHECK(std::abs(finder.x() - before) < 0.05);

	SubjectFinder empty;
	empty.reset(0.5);
	Stage bare;
	for (int i = 0; i < 40; ++i)
		empty.feed(bare.draw(-1), W, H);
	CHECK(!empty.sure());
	CHECK(std::abs(empty.x() - 0.5) < 0.001);
}

TEST_CASE("tracking: a cut or a bright screen change is not a speaker")
{
	Stage stage;
	SubjectFinder finder;
	finder.reset(0.5);
	for (int i = 0; i < 10; ++i)
		finder.feed(stage.draw(0.5 + 0.004 * i), W, H);
	const double before = finder.x();
	for (int i = 0; i < 6; ++i)
		finder.feed(std::vector<uint8_t>(size_t(W * H), uint8_t(i % 2 ? 230 : 20)), W, H);
	CHECK(!finder.sure());
	CHECK(finder.x() == before);
}

TEST_CASE("tracking: a face counts more than movement elsewhere")
{
	Stage stage;
	SubjectFinder finder;
	finder.reset(0.5);
	finder.feed(stage.draw(0.7), W, H);
	finder.sawFace(0.7);
	CHECK(finder.x() == 0.7);
	for (int i = 0; i < 6; ++i)
		finder.feed(stage.draw(0.7, (i % 2) * 40), W, H);
	CHECK(std::abs(finder.x() - 0.7) < 0.03);
}

TEST_CASE("tracking: broken pictures are ignored")
{
	SubjectFinder finder;
	finder.reset(0.3);
	finder.feed({}, 320, 180);
	finder.feed(std::vector<uint8_t>(10), 320, 180);
	finder.feed(std::vector<uint8_t>(64), 8, 8);
	CHECK(finder.x() == 0.3);
	CHECK(!finder.sure());
}

TEST_CASE("tracking: the frame ignores small steps and glides to larger ones without swinging past")
{
	FramePath path;
	path.reset(0.5);
	for (int i = 0; i < 60; ++i)
		path.step(0.53, 0.33, 1 / 30.0);
	CHECK(path.center() == 0.5);
	double last = 0.5, fastest = 0, highest = 0;
	for (int i = 0; i < 150; ++i) {
		const double c = path.step(0.7, 0.33, 1 / 30.0);
		highest = std::max(highest, c);
		fastest = std::max(fastest, c - last);
		last = c;
	}
	CHECK(std::abs(last - 0.7) < 0.01);
	CHECK(highest < 0.72);
	CHECK(fastest < 0.021); // 0.6 of the picture a second at most
	for (int i = 0; i < 300; ++i)
		path.step(1.0, 0.33, 1 / 30.0);
	CHECK(path.center() <= 1 - 0.33 / 2 + 1e-9);
}

TEST_CASE("tracking: the crop never leaves the picture")
{
	CHECK(cropLeft(0.5, 1920, 640) == 640);
	CHECK(cropLeft(0.0, 1920, 640) == 0);
	CHECK(cropLeft(1.0, 1920, 640) == 1280);
	CHECK(cropLeft(0.9, 600, 640) == 0);
}
