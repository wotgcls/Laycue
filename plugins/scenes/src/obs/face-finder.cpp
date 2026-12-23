#include "obs/face-finder.hpp"

#ifndef _WIN32

namespace laycue {

std::unique_ptr<FaceFinder> FaceFinder::make()
{
	return nullptr;
}

} // namespace laycue

#else

#ifndef NOMINMAX
#define NOMINMAX
#endif
#pragma warning(push, 0)
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.FaceAnalysis.h>
#include <winrt/Windows.Storage.Streams.h>
#pragma warning(pop)

#include <cmath>

namespace laycue {

namespace {

using winrt::Windows::Graphics::Imaging::BitmapPixelFormat;
using winrt::Windows::Graphics::Imaging::SoftwareBitmap;
using winrt::Windows::Media::FaceAnalysis::FaceDetector;

class WindowsFaceFinder : public FaceFinder {
public:
	explicit WindowsFaceFinder(FaceDetector detector) : detector_(std::move(detector)) {}

	bool find(const std::vector<uint8_t> &grey, int width, int height, double nearX, double &x) override
	{
		if (broken_ || width <= 0 || height <= 0 || grey.size() != size_t(width) * size_t(height))
			return false;
		try {
			winrt::Windows::Storage::Streams::DataWriter writer;
			writer.WriteBytes(winrt::array_view<const uint8_t>(grey.data(), grey.data() + grey.size()));
			SoftwareBitmap picture(BitmapPixelFormat::Gray8, width, height);
			picture.CopyFromBuffer(writer.DetachBuffer());
			const auto faces = detector_.DetectFacesAsync(picture).get();
			bool found = false;
			for (const auto &face : faces) {
				const auto box = face.FaceBox();
				const double at = (double(box.X) + double(box.Width) / 2.0) / width;
				if (!found || std::abs(at - nearX) < std::abs(x - nearX))
					x = at;
				found = true;
			}
			return found;
		} catch (...) {
			broken_ = true; // movement alone from here on
			return false;
		}
	}

private:
	FaceDetector detector_;
	bool broken_ = false;
};

} // namespace

std::unique_ptr<FaceFinder> FaceFinder::make()
{
	try {
		winrt::init_apartment(winrt::apartment_type::multi_threaded);
		if (!FaceDetector::IsSupported() ||
		    !FaceDetector::IsBitmapPixelFormatSupported(BitmapPixelFormat::Gray8))
			return nullptr;
		return std::make_unique<WindowsFaceFinder>(FaceDetector::CreateAsync().get());
	} catch (...) {
		return nullptr;
	}
}

} // namespace laycue

#endif
