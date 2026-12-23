#include "obs/moving-backdrop.hpp"

#include "obs/picture-layer.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QImage>
#include <QPainter>
#include <QRadialGradient>
#include <QString>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace laycue {

namespace {

constexpr double kFrame = 1.0 / 30.0;
constexpr int kSmallWidth = 320; // a blurred picture needs no more

struct Backdrop {
	obs_source_t *source = nullptr;
	std::mutex mutex;
	QString file;
	bool soft = true;
	bool load = true;
	QImage picture;    // blurred ones only: the picture, small
	QColor colours[2]; // two of its colours, brighter, that drift over it
	PictureLayer layer;
	double seconds = 0.0;
	double since = 1.0;
	uint32_t w = 1920, h = 1080;
};

void canvasSize(uint32_t &w, uint32_t &h)
{
	obs_video_info ovi;
	if (obs_get_video_info(&ovi) && ovi.base_width > 0 && ovi.base_height > 0) {
		w = ovi.base_width;
		h = ovi.base_height;
	}
}

void update(void *data, obs_data_t *settings)
{
	auto *b = static_cast<Backdrop *>(data);
	try {
		std::lock_guard<std::mutex> lock(b->mutex);
		const char *file = obs_data_get_string(settings, "file");
		b->file = QString::fromUtf8(file ? file : "");
		b->soft = obs_data_get_bool(settings, kMovingBackdropSoft);
		b->load = true; // the same file can hold a new picture
	} catch (...) {
		obs_log(LOG_ERROR, "Animated background: could not apply settings");
	}
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *b = new Backdrop();
	b->source = source;
	canvasSize(b->w, b->h);
	update(b, settings);
	return b;
}

void destroy(void *data)
{
	auto *b = static_cast<Backdrop *>(data);
	if (b->layer.texture) {
		obs_enter_graphics();
		b->layer.destroy();
		obs_leave_graphics();
	}
	delete b;
}

QColor brighter(QRgb pixel)
{
	QColor c = QColor::fromRgb(pixel);
	return QColor::fromHsvF(c.hsvHueF() < 0 ? 0.0f : c.hsvHueF(), std::min(1.0f, c.hsvSaturationF() * 1.05f),
				std::min(1.0f, c.valueF() * 1.5f + 0.12f));
}

void loadPicture(Backdrop &b)
{
	b.load = false;
	const QImage picture(b.file);
	if (picture.isNull()) {
		b.picture = QImage();
		b.layer.clear();
		return;
	}
	const QSize canvas{int(b.w), int(b.h)};
	if (b.soft) {
		b.picture = picture.scaled(kSmallWidth, std::max(4, kSmallWidth * canvas.height() / canvas.width()),
					   Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
				    .convertToFormat(QImage::Format_RGB32);
		b.colours[0] = brighter(b.picture.pixel(b.picture.width() / 5, b.picture.height() / 3));
		b.colours[1] = brighter(b.picture.pixel(b.picture.width() * 4 / 5, b.picture.height() * 2 / 3));
		b.since = kFrame;
		return;
	}
	// The picture covers the whole screen; the graphics card moves it.
	QImage cover = picture.scaled(canvas, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	cover = cover.copy((cover.width() - canvas.width()) / 2, (cover.height() - canvas.height()) / 2, canvas.width(),
			   canvas.height());
	b.layer.set(cover, QRect(QPoint(0, 0), canvas));
}

// A blurred picture at one moment: it sways, and two of its colours drift over it.
QImage softFrame(const Backdrop &b)
{
	const double t = b.seconds, w = b.picture.width(), h = b.picture.height();
	QImage image(b.picture.size(), QImage::Format_RGB32);
	QPainter p(&image);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	const double zoom = 1.3;
	const QPointF at(-w * (zoom - 1) * (0.5 + 0.45 * std::sin(t * 0.17)),
			 -h * (zoom - 1) * (0.5 + 0.45 * std::cos(t * 0.21)));
	p.drawImage(QRectF(at, QSizeF(w * zoom, h * zoom)), b.picture);
	for (int i = 0; i < 2; ++i) {
		const QPointF centre(w * (0.5 + 0.46 * std::sin(t * (0.23 + 0.06 * i) + i * 2.6)),
				     h * (0.5 + 0.42 * std::cos(t * (0.19 + 0.07 * i) + i * 1.3)));
		QRadialGradient glow(centre, w * (0.42 + 0.05 * std::sin(t * 0.4 + i)));
		QColor c = b.colours[i];
		c.setAlpha(120);
		glow.setColorAt(0.0, c);
		c.setAlpha(0);
		glow.setColorAt(1.0, c);
		p.fillRect(image.rect(), glow);
	}
	return image;
}

void tick(void *data, float seconds)
{
	auto *b = static_cast<Backdrop *>(data);
	try {
		std::lock_guard<std::mutex> lock(b->mutex);
		// Off screen it stands still, but its first picture is ready: Laycue's small pictures of a scene show it too.
		if (!obs_source_showing(b->source) && !b->load)
			return;
		uint32_t w = b->w, h = b->h;
		canvasSize(w, h);
		if (w != b->w || h != b->h) {
			b->w = w;
			b->h = h;
			b->load = true;
		}
		if (b->load)
			loadPicture(*b);
		b->seconds += std::max(0.0f, seconds);
		b->since += std::max(0.0f, seconds);
		if (b->soft && !b->picture.isNull() && b->since >= kFrame) {
			b->since = 0.0;
			b->layer.set(softFrame(*b), QRect(0, 0, int(b->w), int(b->h)));
		}
	} catch (...) {
		obs_log(LOG_ERROR, "Animated background: could not draw a frame");
	}
}

void render(void *data, gs_effect_t *effect)
{
	auto *b = static_cast<Backdrop *>(data);
	try {
		std::lock_guard<std::mutex> lock(b->mutex);
		if (!effect)
			return;
		gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");
		if (b->soft) {
			b->layer.draw(image);
			return;
		}
		// A slow drift, always a little larger than the screen so no edge ever shows.
		const double zoom = 1.08 + 0.035 * std::sin(b->seconds * 0.11);
		const double roomX = b->w * (zoom - 1.0), roomY = b->h * (zoom - 1.0);
		gs_matrix_push();
		gs_matrix_translate3f(float(-roomX * (0.5 + 0.45 * std::sin(b->seconds * 0.13))),
				      float(-roomY * (0.5 + 0.45 * std::cos(b->seconds * 0.17))), 0.0f);
		gs_matrix_scale3f(float(zoom), float(zoom), 1.0f);
		b->layer.draw(image);
		gs_matrix_pop();
	} catch (...) {
		obs_log(LOG_ERROR, "Animated background: could not draw");
	}
}

} // namespace

void registerMovingBackdrop()
{
	obs_source_info info = {};
	info.id = kMovingBackdropId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CAP_DISABLED;
	info.get_name = [](void *) {
		return obs_module_text("Laycue.Layout.MovingName");
	};
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_width = [](void *data) {
		return static_cast<Backdrop *>(data)->w;
	};
	info.get_height = [](void *data) {
		return static_cast<Backdrop *>(data)->h;
	};
	info.video_tick = tick;
	info.video_render = render;
	info.icon_type = OBS_ICON_TYPE_IMAGE;
	obs_register_source(&info);
}

} // namespace laycue
