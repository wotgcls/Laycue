#include "slides/slide-style.hpp"

#include <algorithm>

namespace laycue::slides {

void sanitize(SlideStyle &s)
{
	s.layout = std::clamp(s.layout, 0, kLayoutCount - 1);
	s.fill = std::clamp(s.fill, 0, kFillCount - 1);
	s.textCase = std::clamp(s.textCase, 0, int(TextCase::FirstLetter));
	s.sizePercent = std::clamp(s.sizePercent, kMinSize, kMaxSize);
	s.align = std::clamp(s.align, 0, int(Align::Right));
	s.font = std::clamp(s.font, 0, kFontCount - 1);
	s.decor = std::clamp(s.decor, 0, kDecorCount - 1);
	s.transition = std::clamp(s.transition, 0, int(Transition::Cut));
	s.line = std::clamp(s.line, 0, kAccentLineCount - 1);
	s.texture = std::clamp(s.texture, 0, kTextureCount - 1);
	s.life = std::clamp(s.life, 0, motion::kLifeCount - 1);
	s.direction = std::clamp(s.direction, 0, kDirectionCount - 1);
	if (s.label.size() > kMaxLabel) {
		size_t end = kMaxLabel;
		while (end > 0 && (static_cast<unsigned char>(s.label[end]) & 0xC0) == 0x80)
			--end; // never cut a letter in half
		s.label.resize(end);
	}
	s.color1 &= 0xFFFFFF;
	s.color2 &= 0xFFFFFF;
	s.color3 &= 0xFFFFFF;
	s.text &= 0xFFFFFF;
	s.accent &= 0xFFFFFF;
	if (s.fill == int(Fill::Picture) && s.picture.empty())
		s.fill = int(Fill::Gradient); // no picture chosen yet: the gradient stands in
}

void copyBackground(const SlideStyle &from, SlideStyle &to)
{
	to.fill = from.fill;
	to.color1 = from.color1;
	to.color2 = from.color2;
	to.color3 = from.color3;
	to.picture = from.picture;
	to.texture = from.texture;
	to.direction = from.direction;
}

motion::Life lifeOf(const SlideStyle &s)
{
	using motion::Life;
	if (s.life != int(Life::Auto))
		return Life(s.life);
	if (s.fill != int(Fill::Solid) && s.fill != int(Fill::Gradient) && s.fill != int(Fill::SeeThrough))
		return Life::Off; // no bar, or a picture or colours that already have their own character
	switch (Texture(s.texture)) {
	case Texture::Snow:
		return Life::Snow;
	case Texture::Gold:
		return Life::Sparkle;
	case Texture::Waves:
		return Life::Glow;
	case Texture::Ribs:
		return Life::Blinds;
	case Texture::Rays:
		return Life::Glow;
	default:
		// A bar folds quietly; a whole screen of words stays still.
		return s.layout == int(Layout::FullScreen) ? Life::Off : Life::Blinds;
	}
}

bool isAnimated(const SlideStyle &style)
{
	return style.decor != int(Decor::None) || style.fill == int(Fill::Moving) ||
	       style.line == int(AccentLine::Sweep) || lifeOf(style) != motion::Life::Off;
}

SlideStyle partStyle(const SlideStyle &style)
{
	SlideStyle s = style;
	s.layout = int(Layout::FullScreen);
	if (s.fill == int(Fill::None) || s.fill == int(Fill::SeeThrough) || s.fill == int(Fill::Moving))
		s.fill = int(Fill::Gradient);
	s.decor = int(Decor::None);
	s.align = int(Align::Centre);
	s.sizePercent = std::min(kMaxSize, s.sizePercent * 5 / 4); // a part is smaller than the screen
	sanitize(s);
	return s;
}

} // namespace laycue::slides
