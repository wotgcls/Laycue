#include "core/subject-track.hpp"

#include <algorithm>
#include <cmath>

namespace laycue {

namespace {

constexpr int kColumns = 160;          // pictures are shrunk to this width
constexpr float kChange = 11.0f;       // a pixel moved if its grey changed by more
constexpr double kTooMuch = 0.40;      // more of the picture than this changed: a cut, a pan, a screen; not a person
constexpr double kBodyWidth = 0.13;    // about how wide a speaker is in a stage shot
constexpr double kNear = 0.16;         // how far from the last place movement counts fully
constexpr int kLookW = 8, kLookH = 14; // half the size of the remembered patch
constexpr double kAlike = 0.72;

} // namespace

void SubjectFinder::reset(double start)
{
	*this = SubjectFinder();
	x_ = std::clamp(start, 0.0, 1.0);
}

SubjectFinder::Small SubjectFinder::shrink(const std::vector<uint8_t> &grey, int width, int height)
{
	Small s;
	if (width < 16 || height < 16 || grey.size() < size_t(width) * size_t(height))
		return s;
	s.w = std::min(kColumns, width);
	s.h = std::max(8, int(std::lround(double(height) * s.w / width)));
	s.p.resize(size_t(s.w) * size_t(s.h));
	for (int y = 0; y < s.h; ++y) {
		const int y0 = y * height / s.h, y1 = std::max(y0 + 1, (y + 1) * height / s.h);
		for (int x = 0; x < s.w; ++x) {
			const int x0 = x * width / s.w, x1 = std::max(x0 + 1, (x + 1) * width / s.w);
			int sum = 0;
			for (int yy = y0; yy < y1; ++yy) {
				for (int xx = x0; xx < x1; ++xx)
					sum += grey[size_t(yy) * size_t(width) + size_t(xx)];
			}
			s.p[size_t(y) * size_t(s.w) + size_t(x)] = float(sum) / float((y1 - y0) * (x1 - x0));
		}
	}
	return s;
}

void SubjectFinder::sawFace(double x)
{
	x_ = std::clamp(x, 0.0, 1.0);
	sure_ = true;
	faceFresh_ = 8;
	if (!before_.p.empty())
		remember(before_);
}

void SubjectFinder::feed(const std::vector<uint8_t> &grey, int width, int height)
{
	Small now = shrink(grey, width, height);
	if (now.p.empty()) {
		sure_ = false;
		return;
	}
	if (now.w != before_.w || now.h != before_.h) {
		energy_.assign(size_t(now.w), 0.0f);
		look_.clear();
		before_ = std::move(now);
		sure_ = false;
		return;
	}
	if (faceFresh_ > 0) {
		--faceFresh_;
		sure_ = findLookalike(now); // between two faces only the look is followed, not every moving hand
	} else {
		sure_ = findMoving(now) || findLookalike(now);
	}
	before_ = std::move(now);
}

bool SubjectFinder::findMoving(const Small &now)
{
	std::vector<float> column(size_t(now.w), 0.0f);
	int changed = 0;
	double rowSum = 0, rowWeight = 0;
	for (int y = 0; y < now.h; ++y) {
		// Heads in the front rows live at the bottom of the picture.
		const float weight = y > now.h * 0.85 ? 0.25f : 1.0f;
		for (int x = 0; x < now.w; ++x) {
			if (std::abs(now.at(x, y) - before_.at(x, y)) <= kChange)
				continue;
			++changed;
			column[size_t(x)] += weight;
			rowSum += y;
			rowWeight += 1;
		}
	}
	if (changed > kTooMuch * now.w * now.h) {
		std::fill(energy_.begin(), energy_.end(), 0.0f);
		look_.clear(); // a new picture altogether: what the speaker looked like no longer counts
		return false;
	}
	for (size_t i = 0; i < energy_.size(); ++i)
		energy_[i] = energy_[i] * 0.6f + column[i];

	const int body = std::max(4, int(std::lround(kBodyWidth * now.w)));
	double best = 0, bestRaw = 0;
	int bestAt = -1;
	for (int x = 0; x + body <= now.w; ++x) {
		double sum = 0;
		for (int i = x; i < x + body; ++i)
			sum += double(energy_[size_t(i)]);
		const double away = ((x + body / 2.0) / now.w - x_) / kNear;
		const double score = sum * (0.2 + 0.8 * std::exp(-0.5 * away * away));
		if (score > best) {
			best = score;
			bestRaw = sum;
			bestAt = x;
		}
	}
	// A person moving stirs a good part of a body's width; a flicker or noise does not.
	if (bestAt < 0 || bestRaw < now.h * 0.35)
		return false;
	double weighted = 0;
	for (int i = bestAt; i < bestAt + body; ++i)
		weighted += (i + 0.5) * double(energy_[size_t(i)]);
	const double found = weighted / bestRaw / now.w;
	// Movement far away must keep going before the frame goes to it; nearby it is taken at once.
	const double trust = std::abs(found - x_) > 2 * kNear ? 0.25 : 0.7;
	x_ += (found - x_) * trust;
	if (rowWeight > 0)
		y_ += (std::clamp(rowSum / rowWeight / now.h, 0.2, 0.7) - y_) * 0.3;
	remember(now);
	return true;
}

void SubjectFinder::remember(const Small &now)
{
	const int cx = std::clamp(int(x_ * now.w), kLookW, now.w - kLookW - 1);
	const int cy =
		std::clamp(int(y_ * now.h), std::min(kLookH, now.h / 2), std::max(now.h / 2, now.h - kLookH - 1));
	if (now.w <= 2 * kLookW + 1 || now.h <= 2 * kLookH + 1)
		return;
	std::vector<float> patch;
	patch.reserve(size_t((2 * kLookW + 1) * (2 * kLookH + 1)));
	for (int y = -kLookH; y <= kLookH; ++y) {
		for (int x = -kLookW; x <= kLookW; ++x)
			patch.push_back(now.at(cx + x, cy + y));
	}
	look_ = std::move(patch);
}

bool SubjectFinder::findLookalike(const Small &now)
{
	if (look_.empty())
		return false;
	const double n = double(look_.size());
	double mean = 0;
	for (float v : look_)
		mean += double(v);
	mean /= n;
	double spread = 0;
	for (float v : look_)
		spread += (double(v) - mean) * (double(v) - mean);
	if (spread < n * 9)
		return false; // a plain patch matches everywhere

	const int cy =
		std::clamp(int(y_ * now.h), std::min(kLookH, now.h / 2), std::max(now.h / 2, now.h - kLookH - 1));
	const int from = std::max(kLookW, int((x_ - kNear) * now.w));
	const int to = std::min(now.w - kLookW - 1, int((x_ + kNear) * now.w));
	double best = 0;
	int bestAt = -1;
	for (int cx = from; cx <= to; ++cx) {
		double m = 0, mm = 0, cross = 0;
		size_t i = 0;
		for (int y = -kLookH; y <= kLookH; ++y) {
			for (int x = -kLookW; x <= kLookW; ++x, ++i) {
				const double v = double(now.at(cx + x, cy + y));
				m += v;
				mm += v * v;
				cross += v * (double(look_[i]) - mean);
			}
		}
		const double own = mm - m * m / n;
		const double alike = own > 1 ? cross / std::sqrt(own * spread) : 0;
		if (alike > best) {
			best = alike;
			bestAt = cx;
		}
	}
	if (best < kAlike)
		return false;
	const double found = (bestAt + 0.5) / now.w;
	if (std::abs(found - x_) > 1.5 / now.w)
		x_ += (found - x_) * 0.6;
	return true;
}

void FramePath::reset(double center)
{
	center_ = std::clamp(center, 0.0, 1.0);
	speed_ = 0;
	seen_ = center_;
	seenSpeed_ = 0;
	moving_ = false;
}

double FramePath::step(double target, double share, double seconds)
{
	const double half = std::clamp(share, 0.0, 1.0) / 2;
	const double dt = std::clamp(seconds, 0.0, 0.1);

	// How fast the speaker walks, so the frame can aim ahead instead of trailing behind.
	constexpr double kSee = 5.0, kLead = 1.15, kStride = 0.03, kGesture = 0.045;
	const double miss = target - seen_;
	// A jump is a correction, not a walk: only what a person could have walked counts towards the speed.
	seenSpeed_ += kSee * kSee * std::clamp(miss, -kStride, kStride) * dt;
	seenSpeed_ *= std::abs(miss) > 2 * kStride ? 1 - 4 * dt : 1.0;
	seen_ += (seenSpeed_ + 2 * kSee * miss) * dt;
	const double walk = std::copysign(std::max(0.0, std::abs(seenSpeed_) - kGesture), seenSpeed_);
	const double aim = std::clamp(walk * kLead, -share * 0.45, share * 0.45);
	const double goal = std::clamp(seen_ + aim, half, 1 - half); // the frame stays inside the picture

	const double off = goal - center_;
	if (!moving_ && std::abs(off) > share * 0.16)
		moving_ = true;
	if (!moving_ || dt <= 0)
		return center_;
	// A spring that never overshoots, with a limit on how fast the frame may travel.
	constexpr double kPull = 3.2, kFastest = 0.6;
	speed_ += (kPull * kPull * off - 2 * kPull * speed_) * dt;
	speed_ = std::clamp(speed_, -kFastest, kFastest);
	center_ = std::clamp(center_ + speed_ * dt, half, 1 - half);
	if (std::abs(goal - center_) < share * 0.015 && std::abs(speed_) < 0.01) {
		moving_ = false;
		speed_ = 0;
	}
	return center_;
}

int cropLeft(double center, double sourceWidth, double shown)
{
	if (shown >= sourceWidth)
		return 0;
	return int(std::lround(std::clamp(center * sourceWidth - shown / 2, 0.0, sourceWidth - shown)));
}

} // namespace laycue
