#include "packs/pack-link.hpp"

#include "packs/pack-file.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QDynamicPropertyChangeEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariant>
#include <QWidget>

namespace laycue::packs {

namespace {

constexpr const char *kProperty = "laycueThemePack";
constexpr const char *kParts = "laycueThemeParts"; // which panels the pack is for
constexpr const char *kBefore = "laycueLookBefore";
constexpr const char *kBeforeParts = "laycueLookBeforeParts";
constexpr const char *kLookPrefix = "laycueLook_";

QWidget *mainWindow()
{
	return static_cast<QWidget *>(obs_frontend_get_main_window());
}

class Listener : public QObject {
public:
	Listener(QObject *parent, const char *part, std::function<void(const ThemePack &)> use)
		: QObject(parent),
		  part_(QString::fromLatin1(part)),
		  use_(std::move(use))
	{
		if (QWidget *window = mainWindow())
			window->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *object, QEvent *event) override
	{
		if (event->type() == QEvent::DynamicPropertyChange &&
		    static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == kProperty) {
			try {
				ThemePack pack;
				QString error;
				const QByteArray json = object->property(kProperty).toByteArray();
				if (!json.isEmpty() && object->property(kParts).toStringList().contains(part_) &&
				    fromJson(json, QString(), pack, error))
					use_(pack);
			} catch (...) {
				blog(LOG_ERROR, "Laycue: a panel could not take on the theme pack");
			}
		}
		return QObject::eventFilter(object, event);
	}

private:
	QString part_;
	std::function<void(const ThemePack &)> use_;
};

class LookListener : public QObject {
public:
	LookListener(QObject *parent, const char *what, std::function<void()> heard)
		: QObject(parent),
		  property_(QByteArray(kLookPrefix) + what),
		  heard_(std::move(heard))
	{
		if (QWidget *window = mainWindow())
			window->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *object, QEvent *event) override
	{
		if (event->type() == QEvent::DynamicPropertyChange &&
		    static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == property_) {
			try {
				heard_();
			} catch (...) {
				blog(LOG_ERROR, "Laycue: a panel could not take on the new look");
			}
		}
		return QObject::eventFilter(object, event);
	}

private:
	QByteArray property_;
	std::function<void()> heard_;
};

} // namespace

namespace {
void dress(const QByteArray &json, const QStringList &parts)
{
	if (QWidget *window = mainWindow()) {
		window->setProperty(kParts, parts);
		window->setProperty(kProperty, QByteArray()); // so choosing the same pack again is heard too
		window->setProperty(kProperty, json);
	}
}
} // namespace

QStringList allParts()
{
	return {QStringLiteral("scripture"), QStringLiteral("lyrics"), QStringLiteral("title"),
		QStringLiteral("clock")};
}

void rememberLook(const QStringList &parts)
{
	if (QWidget *window = mainWindow()) {
		window->setProperty(kBefore, toJson(currentLook(), false));
		window->setProperty(kBeforeParts, parts);
	}
}

void applyPack(const ThemePack &pack, const QStringList &parts)
{
	rememberLook(parts);
	dress(toJson(pack, false), parts);
}

void dressParts(const ThemePack &pack, const QStringList &parts)
{
	dress(toJson(pack, false), parts);
}

bool canUndoPack()
{
	QWidget *window = mainWindow();
	return window && !window->property(kBefore).toByteArray().isEmpty();
}

void undoPack()
{
	if (!canUndoPack())
		return;
	QWidget *window = mainWindow();
	const QByteArray json = window->property(kBefore).toByteArray();
	const QStringList parts = window->property(kBeforeParts).toStringList();
	window->setProperty(kBefore, QByteArray());
	dress(json, parts);
}

void onPackApplied(QObject *parent, const char *part, std::function<void(const ThemePack &)> use)
{
	new Listener(parent, part, std::move(use));
}

void onLookPublished(QObject *parent, const char *what, std::function<void()> heard)
{
	new LookListener(parent, what, std::move(heard));
}

bool isPublished(const char *what)
{
	QWidget *window = mainWindow();
	return window && window->property((QByteArray(kLookPrefix) + what).constData()).isValid();
}

void publishLook(const char *what, const QByteArray &json)
{
	if (QWidget *window = mainWindow())
		window->setProperty((QByteArray(kLookPrefix) + what).constData(), json);
}

ThemePack currentLook()
{
	ThemePack pack = builtInPacks().front();
	QWidget *window = mainWindow();
	if (!window)
		return pack;
	QString error;
	const QByteArray last = window->property(kProperty).toByteArray();
	if (!last.isEmpty())
		fromJson(last, QString(), pack, error);
	const auto look = [window](const char *what) {
		return window->property((QByteArray(kLookPrefix) + what).constData()).toByteArray();
	};
	styleFromJson(look("lyrics"), pack.lyrics);
	styleFromJson(look("scripture"), pack.scripture);
	const QJsonObject title = QJsonDocument::fromJson(look("title")).object();
	if (!title.isEmpty()) {
		pack.title.clear();
		for (auto it = title.begin(); it != title.end(); ++it)
			pack.title[it.key().toStdString()] = it.value().toString().toStdString();
	}
	const QJsonObject clock = QJsonDocument::fromJson(look("clock")).object();
	if (!clock.isEmpty()) {
		pack.clock.design = clock["design"].toInt(pack.clock.design);
		pack.clock.text = uint32_t(clock["text"].toInt(int(pack.clock.text)));
		pack.clock.accent = uint32_t(clock["accent"].toInt(int(pack.clock.accent)));
		pack.clock.panel = uint32_t(clock["panel"].toInt(int(pack.clock.panel)));
	}
	return pack;
}

} // namespace laycue::packs
