// A calm, out-of-focus background for a whole screen: a picture, or the background of a Bible or song look, softly
// blurred. Qt only.
#pragma once

#include "slides/slide-style.hpp"

#include <QImage>
#include <QSize>

namespace laycue::slides {

// The picture covers the screen, blurred and a little darker so what stands in front of it leads.
QImage softPicture(const QImage &picture, const QSize &canvas);

// The same from a look: its picture when it has one, else its colours.
QImage softBackdrop(const SlideStyle &look, const QSize &canvas);

} // namespace laycue::slides
