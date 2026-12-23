// Finds a face in a small grey picture with the face finder that is part of Windows 10 and 11. Nothing is downloaded,
// nothing leaves the computer and nobody is recognised: the answer is only where a face is. Other systems have none,
// and Laycue then follows movement alone.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace laycue {

class FaceFinder {
public:
	virtual ~FaceFinder() = default;
	// The face nearest `nearX` (0..1 across); false when there is none. Call from the thread that made the finder.
	virtual bool find(const std::vector<uint8_t> &grey, int width, int height, double nearX, double &x) = 0;

	static std::unique_ptr<FaceFinder> make(); // null when this computer has none
};

} // namespace laycue
