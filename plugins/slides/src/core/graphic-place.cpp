#include "core/graphic-place.hpp"

namespace laycue::present {

GraphicBox graphicBox(int place, int size, double canvasWidth, double canvasHeight)
{
	if (place <= int(Place::FullFrame) || place >= int(Place::Count))
		return {0, 0, canvasWidth, canvasHeight};
	const double share = size <= int(GraphicSize::Small) ? 0.10 : size == int(GraphicSize::Medium) ? 0.16 : 0.24;
	const double marginX = canvasWidth * 0.035, marginY = canvasHeight * 0.05;
	GraphicBox box;
	box.width = canvasWidth * share;
	box.height = canvasHeight * share;
	const bool right = place == int(Place::TopRight) || place == int(Place::BottomRight);
	const bool bottom = place == int(Place::BottomLeft) || place == int(Place::BottomRight);
	box.x = right ? canvasWidth - marginX - box.width : marginX;
	box.y = bottom ? canvasHeight - marginY - box.height : marginY;
	return box;
}

bool looksFullScreen(double width, double height)
{
	return width >= 1000 && height > 0 && width / height > 1.7 && width / height < 1.85;
}

} // namespace laycue::present
