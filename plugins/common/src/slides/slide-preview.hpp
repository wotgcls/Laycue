// A small picture of a look as it would appear over the camera: for the galleries.
#pragma once

#include "slides/slide-style.hpp"

#include <QImage>
#include <QSize>
#include <QString>

namespace laycue::slides {

QImage previewSlide(const SlideStyle &style, const QString &text, const QString &caption, const QSize &size);

// The stand-in for the camera: a dim stage with someone speaking.
QImage previewStage(const QSize &size);

} // namespace laycue::slides
