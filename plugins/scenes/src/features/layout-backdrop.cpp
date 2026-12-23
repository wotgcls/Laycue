#include "features/layout-backdrop.hpp"

#include "core/frame-style.hpp"
#include "core/geometry.hpp"
#include "core/layouts.hpp"
#include "features/app.hpp"
#include "features/layout-frame.hpp"
#include "obs/layout-scene.hpp"
#include "obs/pixel-reader.hpp"
#include "obs/scene-reader.hpp"
#include "obs/scene-util.hpp"
#include "packs/pack-file.hpp"
#include "packs/pack-link.hpp"
#include "slides/soft-backdrop.hpp"

#include <obs-module.h>
#include <obs.hpp>
#include <plugin-support.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QUuid>

#include <cmath>
#include <vector>

namespace laycue {

namespace {

QImage toImage(const RgbaImage &p)
{
	if (p.empty())
		return QImage();
	return QImage(p.pixels.data(), p.width, p.height, p.width * 4, QImage::Format_RGBA8888).copy();
}

Metal metalFor(const QImage &picture)
{
	const QImage small = picture.scaled(160, 90, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
				     .convertToFormat(QImage::Format_RGBA8888);
	std::vector<uint8_t> pixels;
	pixels.reserve(size_t(small.width()) * size_t(small.height()) * 4);
	for (int y = 0; y < small.height(); ++y)
		pixels.insert(pixels.end(), small.constScanLine(y), small.constScanLine(y) + small.width() * 4);
	return chooseMetal(averageColor(pixels, small.width(), small.height()));
}

// All or nothing, so OBS never loads half a picture.
bool save(const QImage &image, const std::string &path)
{
	const QString name = QString::fromStdString(path);
	QDir().mkpath(QFileInfo(name).absolutePath());
	QSaveFile file(name);
	return !image.isNull() && file.open(QIODevice::WriteOnly) && image.save(&file, "PNG") && file.commit();
}

// Every layout has its own pair of files; two scene collections can both have a layout "ly1".
std::string ownPath(const Layout &layout)
{
	const std::string old = "frames/" + layout.id + ".png";
	const bool shared = layout.framePath.size() >= old.size() &&
			    layout.framePath.compare(layout.framePath.size() - old.size(), old.size(), old) == 0;
	if (!layout.framePath.empty() && !shared)
		return layout.framePath;
	const std::string name =
		"frames/" + layout.id + "-" + QUuid::createUuid().toString(QUuid::Id128).toStdString() + ".png";
	char *path = obs_module_config_path(name.c_str());
	const std::string result = path ? path : "";
	bfree(path);
	return result;
}

std::string lookKey()
{
	const QByteArray json = packs::styleToJson(packs::currentLook().scripture);
	return QCryptographicHash::hash(json, QCryptographicHash::Sha1).toHex().toStdString();
}

std::string keyOf(const std::vector<RectF> &parts)
{
	std::string key;
	for (const RectF &p : parts) {
		for (double v : {p.x, p.y, p.w, p.h})
			key += std::to_string(std::lround(v)) + " ";
	}
	return key;
}

bool filesExist(const Layout &layout)
{
	return QFileInfo::exists(QString::fromStdString(layout.background)) &&
	       QFileInfo::exists(QString::fromStdString(layout.framePath));
}

} // namespace

QImage bibleBackdrop(int width, int height)
{
	return slides::softBackdrop(packs::currentLook().scripture, QSize(width, height));
}

bool drawLayoutPictures(Layout &layout)
{
	if (!findTemplate(layout.templateId))
		return false;
	if (layout.backdrop != Backdrop::Bible && layout.backdropPicture.empty()) {
		layout.background.clear();
		layout.metal.clear();
		layout.bibleLook.clear();
		return true;
	}
	const Canvas canvas = readCanvas();
	const int w = int(canvas.w), h = int(canvas.h);
	const std::string framePath = ownPath(layout);
	if (framePath.empty())
		return false;

	QImage picture;
	std::string background = layout.backdropPicture;
	std::string look;
	if (layout.backdrop == Backdrop::Bible) {
		look = lookKey();
		picture = bibleBackdrop(w, h);
	} else {
		picture = toImage(loadImageFile(layout.backdropPicture));
		if (layout.backdrop == Backdrop::Blurred)
			picture = slides::softPicture(picture, QSize(w, h));
	}
	// The operator's picture can have been moved or deleted since: its frames still fit, in the metal picked before.
	const bool lost = picture.isNull() && !layout.metal.empty() && layout.backdrop == Backdrop::Picture;
	if (picture.isNull() && !lost)
		return false;
	if (layout.backdrop != Backdrop::Picture) {
		background = framePath.substr(0, framePath.size() - 4) + "-back.png";
		// Small is plenty for a blurred picture that OBS keeps redrawing, and quick to load on the air.
		if (!save(layout.animated ? picture.scaledToWidth(480, Qt::SmoothTransformation) : picture, background))
			return false;
	}
	const Metal metal = lost ? (layout.metal == "silver" ? Metal::Silver : Metal::Gold) : metalFor(picture);
	const std::vector<RectF> parts = partBoxes(layout);
	if (!renderFramePicture(framePath, w, h, parts, frameThickness(canvas.w, canvas.h), metal))
		return false;
	layout.background = background;
	layout.framePath = framePath;
	layout.metal = metal == Metal::Silver ? "silver" : "gold";
	layout.bibleLook = look;
	layout.frameVersion = kFrameVersion;
	layout.partsKey = keyOf(parts);
	return true;
}

void arrangeLayout(App &app, const Layout &layout)
{
	if (layout.background.empty()) {
		fitLayout(layout);
		return;
	}
	Layout fresh = layout;
	measureTopRoom(fresh);
	if (keyOf(partBoxes(fresh)) == layout.partsKey || !drawLayoutPictures(fresh)) {
		fitLayout(
			layout); // nothing moved, or the frames can't be drawn: they still match the parts as they were
		return;
	}
	showLayoutPictures(fresh);
	fitLayout(fresh);
	app.modify([&](Config &config) {
		for (Layout &l : config.layouts) {
			if (l.id == fresh.id)
				l = fresh;
		}
	});
}

void refreshLayoutPictures(App &app)
{
	const bool bible =
		packs::isPublished("scripture"); // until the Bible panel is here its pictures stay as they are
	const std::string key = bible ? lookKey() : std::string();
	std::vector<Layout> changed;
	for (const Layout &layout : app.config().layouts) {
		if (layout.background.empty())
			continue;
		const bool newFrames = layout.frameVersion != kFrameVersion;
		if (layout.backdrop == Backdrop::Bible) {
			if (!bible || (layout.bibleLook == key && filesExist(layout) && !newFrames))
				continue;
		} else if (!newFrames) {
			continue;
		}
		Layout fresh = layout;
		if (newFrames)
			measureTopRoom(fresh);
		if (drawLayoutPictures(fresh)) {
			showLayoutPictures(fresh);
			if (newFrames)
				fitLayout(fresh); // the space around the parts changed with them
			changed.push_back(fresh);
		} else {
			obs_log(LOG_WARNING, "Could not redraw the background of layout '%s'", layout.name.c_str());
		}
	}
	if (changed.empty())
		return;
	app.modify([&](Config &config) {
		for (const Layout &fresh : changed) {
			for (Layout &l : config.layouts) {
				if (l.id == fresh.id)
					l = fresh;
			}
		}
	});
}

} // namespace laycue
