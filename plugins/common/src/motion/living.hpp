// Draws the movement over a picture that itself stays still: a light layer cut to the shape of the bar, with the words
// left clear. Small and soft, so it costs little: only this layer is redrawn, never the bar. Qt only.
#pragma once

#include "motion/life.hpp"

#include <QColor>
#include <QImage>
#include <QRect>

namespace laycue::motion {

class Living {
public:
	// `still` is the picture as it stands (see-through around the bar). `accent` and `words` are its colours: the light
	// runs along the first and nothing is drawn over the second.
	// `ribs`: how far apart the design's own upright lines are, in pixels, so that the blinds fall on them. 0: it has none.
	void prepare(const QImage &still, Life life, const QColor &accent, const QColor &words, double ribs = 0.0);
	void clear() { *this = Living(); }
	bool empty() const { return shape_.isNull(); }

	double interval() const { return life_ == Life::Blinds ? 1.0 / 20.0 : 1.0 / 30.0; } // seconds between frames
	QRect box() const { return box_; }                        // where the layer goes on `still`
	QImage frame(double seconds, double opacity = 1.0) const; // to be stretched over box()

private:
	QImage blinds(double seconds) const;

	Life life_ = Life::Off;
	QColor accent_;
	QRect box_;
	double unit_ = 1.0; // one pixel of a 1920-wide picture, in the layer's own pixels
	double slat_ =
		1.0; // the width of a slat, where the first one starts and how much they lean, in the same pixels
	double first_ = 0.0;
	double lean_ = 0.0;
	QImage shape_;   // the bar without its words
	QImage accents_; // only the parts in the accent colour; null when there are none
};

} // namespace laycue::motion
