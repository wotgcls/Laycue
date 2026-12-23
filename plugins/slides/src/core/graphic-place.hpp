// Where a service graphic (the theme of the service, the church logo) sits on the canvas. Pure C++.
#pragma once

namespace laycue::present {

// Saved with the scene collection by number: add new ones at the end.
enum class Place { FullFrame, TopLeft, TopRight, BottomLeft, BottomRight, Count };
enum class GraphicSize { Small, Medium, Large, Count };

struct GraphicBox {
	double x = 0, y = 0, width = 0, height = 0;
};

// The box the graphic is fitted into (its shape is kept). The margins keep it inside the area every TV shows.
GraphicBox graphicBox(int place, int size, double canvasWidth, double canvasHeight);

// A picture the shape of the screen, and big, was drawn to cover it; anything else is a logo for a corner.
bool looksFullScreen(double width, double height);

} // namespace laycue::present
