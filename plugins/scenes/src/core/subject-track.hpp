// Following a speaker across a wide camera picture, for a split screen that only has room for part of it.
//
// SubjectFinder looks at small grey pictures a few times a second and says where the speaker is. It follows movement
// near where the speaker last was, remembers what they look like for when they stand still, and takes a face from
// Windows' own face finder when there is one. When it isn't sure it says so, and the frame stays where it is.
//
// FramePath moves the frame the way a camera operator would: small movements are ignored, larger ones are followed with
// a smooth glide.
//
// Pure logic: no libobs, no Qt. Positions across the picture are 0 (left) to 1 (right).
#pragma once

#include <cstdint>
#include <vector>

namespace laycue {

class SubjectFinder {
public:
	void reset(double start = 0.5);

	// One grey picture, one byte per pixel. Any size; the same size each time.
	void feed(const std::vector<uint8_t> &grey, int width, int height);

	// A face found in the same picture: worth more than movement.
	void sawFace(double x);

	double x() const { return x_; }
	bool sure() const { return sure_; } // the last picture showed where the speaker is

private:
	struct Small {
		int w = 0, h = 0;
		std::vector<float> p;
		float at(int x, int y) const { return p[size_t(y) * size_t(w) + size_t(x)]; }
	};
	static Small shrink(const std::vector<uint8_t> &grey, int width, int height);
	bool findMoving(const Small &now);
	bool findLookalike(const Small &now);
	void remember(const Small &now);

	double x_ = 0.5;
	double y_ = 0.4;
	bool sure_ = false;
	int faceFresh_ = 0; // pictures left in which a face outranks movement
	Small before_;
	std::vector<float> energy_; // movement per column, fading
	std::vector<float> look_;   // the speaker's patch
};

class FramePath {
public:
	void reset(double center);
	// `share`: how much of the picture's width the frame shows (0..1). Returns the frame's centre after `seconds`.
	double step(double target, double share, double seconds);
	double center() const { return center_; }

private:
	double center_ = 0.5;
	double speed_ = 0;
	double seen_ = 0.5;    // the target, smoothed
	double seenSpeed_ = 0; // how fast it moves
	bool moving_ = false;
};

// The left crop, in source pixels, for a frame `shown` pixels wide centred on `center`.
int cropLeft(double center, double sourceWidth, double shown);

} // namespace laycue
