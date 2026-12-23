// A small picture OBS stretches over part of a source, uploaded only when it changed.
#pragma once

#include <graphics/graphics.h>

#include <QImage>
#include <QRect>

#include <cstdint>

namespace laycue {

// A picture drawn over part of the canvas: `frame` is stretched over `box`.
struct PictureLayer {
	QImage frame;
	QRect box;
	bool upload = false;
	gs_texture_t *texture = nullptr;
	uint32_t textureW = 0, textureH = 0;

	void set(const QImage &image, const QRect &where)
	{
		frame = image.isNull() ? QImage() : image.convertToFormat(QImage::Format_RGBA8888);
		box = where;
		upload = true;
	}
	void clear() { frame = QImage(); }
	// Graphics thread only.
	void draw(gs_eparam_t *image)
	{
		if (frame.isNull() || box.isEmpty())
			return;
		const uint32_t w = uint32_t(frame.width()), h = uint32_t(frame.height());
		if (!texture || textureW != w || textureH != h) {
			if (texture)
				gs_texture_destroy(texture);
			const uint8_t *bits = frame.constBits();
			texture = gs_texture_create(w, h, GS_RGBA, 1, &bits, GS_DYNAMIC);
			textureW = w;
			textureH = h;
			upload = false;
		} else if (upload) {
			gs_texture_set_image(texture, frame.constBits(), uint32_t(frame.bytesPerLine()), false);
			upload = false;
		}
		if (!texture)
			return;
		gs_matrix_push();
		gs_matrix_translate3f(float(box.x()), float(box.y()), 0.0f);
		gs_effect_set_texture(image, texture);
		gs_draw_sprite(texture, 0, uint32_t(box.width()), uint32_t(box.height()));
		gs_matrix_pop();
	}
	void destroy()
	{
		if (texture)
			gs_texture_destroy(texture);
		texture = nullptr;
	}
};

} // namespace laycue
