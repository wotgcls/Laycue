#include "obs/picture-source.hpp"

#include <graphics/graphics.h>
#include <obs-module.h>
#include <obs.hpp>
#include <plugin-support.h>

#include <QImage>
#include <QImageReader>
#include <QPainter>

#include <algorithm>
#include <mutex>

namespace laycue::present {

namespace {

constexpr double kMeltSeconds = 0.35;

// Two pictures, how far the second has come in, and how visible the layer is. Colours are multiplied by their
// visibility here, so a slide fading in over another never dips to black.
constexpr const char *kEffect = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture2d image_b;
uniform float mixing;
uniform float opacity;

sampler_state linearClamp {
	Filter = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertData {
	float4 pos : POSITION;
	float2 uv : TEXCOORD0;
};

VertData VSDefault(VertData v_in)
{
	VertData vert_out;
	vert_out.pos = mul(float4(v_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv = v_in.uv;
	return vert_out;
}

float4 PSMelt(VertData v_in) : TARGET
{
	float4 a = image.Sample(linearClamp, v_in.uv);
	float4 b = image_b.Sample(linearClamp, v_in.uv);
	return lerp(a, b, mixing) * opacity;
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(v_in);
		pixel_shader = PSMelt(v_in);
	}
}
)";

struct PictureSource {
	obs_source_t *source = nullptr;
	std::mutex mutex;
	std::string path;
	bool shown = false;
	double opacity = 0.0;
	double mixing = 1.0; // from `before` to `now`
	QImage waiting;      // to be uploaded as `now`
	bool upload = false;
	bool missing = true; // no slide, or its file is gone
	uint32_t width = 1920, height = 1080;
	gs_texture_t *before = nullptr;
	gs_texture_t *now = nullptr;
	gs_effect_t *effect = nullptr;
	bool effectTried = false;
};

std::function<void()> &reveal()
{
	static std::function<void()> f;
	return f;
}

std::string str(const char *s)
{
	return s ? std::string(s) : std::string();
}

void canvasSize(uint32_t &w, uint32_t &h)
{
	obs_video_info ovi;
	if (obs_get_video_info(&ovi) && ovi.base_width > 0 && ovi.base_height > 0) {
		w = ovi.base_width;
		h = ovi.base_height;
	}
}

// The slide on black at the canvas size, its shape kept.
QImage onCanvas(const std::string &path, uint32_t w, uint32_t h)
{
	QImageReader reader(QString::fromStdString(path));
	reader.setAutoTransform(true);
	const QImage picture = reader.read();
	if (picture.isNull())
		return QImage(); // a missing slide leaves the camera in view, never a black screen
	QImage out(int(w), int(h), QImage::Format_RGBA8888_Premultiplied);
	out.fill(Qt::black);
	const QSize fitted = picture.size().scaled(out.size(), Qt::KeepAspectRatio);
	QPainter p(&out);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.drawImage(QPoint((out.width() - fitted.width()) / 2, (out.height() - fitted.height()) / 2),
		    picture.scaled(fitted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
	return out;
}

void update(void *data, obs_data_t *d)
{
	auto *s = static_cast<PictureSource *>(data);
	try {
		const std::string path = str(obs_data_get_string(d, "picture"));
		const bool shown = obs_data_get_bool(d, "shown");
		uint32_t w = 1920, h = 1080;
		canvasSize(w, h);
		bool changed;
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			changed = path != s->path || s->missing || w != s->width || h != s->height;
		}
		// The file is read before the lock is taken, so the picture on screen never waits for the disk.
		QImage picture = changed && !path.empty() ? onCanvas(path, w, h) : QImage();
		std::lock_guard<std::mutex> lock(s->mutex);
		if (changed) {
			s->path = path;
			s->width = w;
			s->height = h;
			s->waiting = std::move(picture);
			s->missing = s->waiting.isNull();
			s->upload = !s->missing;
		}
		s->shown = shown && !s->missing;
	} catch (...) {
		obs_log(LOG_ERROR, "Slides layer: could not read the slide");
	}
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *s = new PictureSource();
	s->source = source;
	update(s, settings);
	s->opacity = s->shown ? 1.0 : 0.0;
	return s;
}

void destroy(void *data)
{
	auto *s = static_cast<PictureSource *>(data);
	obs_enter_graphics();
	if (s->before)
		gs_texture_destroy(s->before);
	if (s->now)
		gs_texture_destroy(s->now);
	if (s->effect)
		gs_effect_destroy(s->effect);
	obs_leave_graphics();
	delete s;
}

void tick(void *data, float seconds)
{
	auto *s = static_cast<PictureSource *>(data);
	std::lock_guard<std::mutex> lock(s->mutex);
	const double step = std::max(0.0, double(seconds)) / kMeltSeconds;
	const double target = s->shown ? 1.0 : 0.0;
	if (s->opacity < target)
		s->opacity = std::min(target, s->opacity + step);
	else if (s->opacity > target)
		s->opacity = std::max(target, s->opacity - step);
	s->mixing = std::min(1.0, s->mixing + step);
}

void render(void *data, gs_effect_t *)
{
	auto *s = static_cast<PictureSource *>(data);
	try {
		std::lock_guard<std::mutex> lock(s->mutex);
		if (!s->effectTried) {
			s->effectTried = true;
			char *errors = nullptr;
			s->effect = gs_effect_create(kEffect, "laycue-slides.effect", &errors);
			if (!s->effect)
				obs_log(LOG_ERROR, "Slides layer: the melt could not start: %s", errors ? errors : "");
			bfree(errors);
		}
		if (s->upload) {
			s->upload = false;
			const uint8_t *bits = s->waiting.constBits();
			gs_texture_t *fresh = gs_texture_create(uint32_t(s->waiting.width()),
								uint32_t(s->waiting.height()), GS_RGBA, 1, &bits, 0);
			s->waiting = QImage();
			if (fresh) {
				if (s->before)
					gs_texture_destroy(s->before);
				s->before = s->now;
				s->now = fresh;
				// While hidden there is nothing to melt from.
				s->mixing = s->before && s->opacity > 0.0 ? 0.0 : 1.0;
			}
		}
		if (!s->now || !s->effect || s->opacity <= 0.0)
			return;
		gs_texture_t *from = s->before && s->mixing < 1.0 ? s->before : s->now;
		gs_effect_set_texture(gs_effect_get_param_by_name(s->effect, "image"), from);
		gs_effect_set_texture(gs_effect_get_param_by_name(s->effect, "image_b"), s->now);
		gs_effect_set_float(gs_effect_get_param_by_name(s->effect, "mixing"), float(s->mixing));
		gs_effect_set_float(gs_effect_get_param_by_name(s->effect, "opacity"), float(s->opacity));
		const bool srgb = gs_framebuffer_srgb_enabled();
		gs_enable_framebuffer_srgb(false);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		while (gs_effect_loop(s->effect, "Draw"))
			gs_draw_sprite(s->now, 0, s->width, s->height);
		gs_blend_state_pop();
		gs_enable_framebuffer_srgb(srgb);
	} catch (...) {
		obs_log(LOG_ERROR, "Slides layer: could not draw");
	}
}

obs_properties_t *properties(void *)
{
	obs_properties_t *props = obs_properties_create();
	if (reveal())
		obs_properties_add_button2(
			props, "laycue_open_panel", obs_module_text("Laycue.Present.OpenPanel"),
			[](obs_properties_t *, obs_property_t *, void *) {
				if (reveal())
					reveal()();
				return true;
			},
			nullptr);
	return props;
}

} // namespace

void registerPictureSource()
{
	obs_source_info info = {};
	info.id = kSlidesSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = [](void *) {
		return obs_module_text("Laycue.Present.SourceName");
	};
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_properties = properties;
	info.get_width = [](void *data) {
		return static_cast<PictureSource *>(data)->width;
	};
	info.get_height = [](void *data) {
		return static_cast<PictureSource *>(data)->height;
	};
	info.video_tick = tick;
	info.video_render = render;
	info.icon_type = OBS_ICON_TYPE_SLIDESHOW;
	obs_register_source(&info);
}

void setPanelReveal(std::function<void()> bringForward)
{
	reveal() = std::move(bringForward);
}

bool sendPicture(const std::string &sourceName, const std::string &picture, bool shown)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(sourceName.c_str());
	if (!source)
		return false;
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "picture", picture.c_str());
	obs_data_set_bool(settings, "shown", shown);
	obs_source_update(source, settings);
	return true;
}

} // namespace laycue::present
