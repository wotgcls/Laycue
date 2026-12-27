#include "ui/laycue-menu.hpp"

#include "ui/text.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QAction>
#include <QDockWidget>
#include <QGuiApplication>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QScreen>
#include <QTimer>

namespace laycue::ui {

namespace {
constexpr const char *kMenuName = "laycueMenu";
constexpr const char *kHelpMenuName = "menuBasic_MainMenu_Help"; // OBS's own Help menu

// Every panel of the pack, as its menu entry reads.
constexpr const char *kPanels[] = {"Bible", "Names", "Scenes", "Slides", "Songs", "Stream", "Timer"};

// Can the operator see this panel right now? Open is not enough: it may be a tab behind another one, or float on
// a screen that is no longer connected.
bool inSight(const QDockWidget *dock)
{
	if (!dock->isVisible() || dock->visibleRegion().isEmpty())
		return false;
	if (!dock->isFloating())
		return true;
	const QRect frame = dock->frameGeometry();
	for (const QScreen *screen : QGuiApplication::screens()) {
		const QRect seen = screen->availableGeometry().intersected(frame);
		if (seen.width() >= 80 && seen.height() >= 80)
			return true;
	}
	return false;
}

// Opens the panel, or brings it forward when it is open but out of sight.
void bringForward(QDockWidget *dock, QMainWindow *window)
{
	dock->show();
	if (dock->isFloating() && !inSight(dock)) {
		const QRect frame = dock->frameGeometry();
		bool reachable = false; // the title bar, to drag it by
		for (const QScreen *screen : QGuiApplication::screens())
			reachable = reachable ||
				    screen->availableGeometry()
						    .intersected(QRect(frame.topLeft(), QSize(frame.width(), 60)))
						    .width() >= 80;
		if (!reachable) {
			const QRect room = (window->screen() ? window->screen() : QGuiApplication::primaryScreen())
						   ->availableGeometry();
			dock->resize(dock->size().boundedTo(room.size() * 0.9));
			dock->move(room.center() - dock->rect().center());
		}
	}
	dock->raise();
	if (dock->isFloating())
		dock->activateWindow();
}

// Panels that are not installed stay in the menu and say how to get them, so nothing is missing without a word.
void addMissing(QMenu *menu)
{
	for (const char *name : kPanels) {
		const QString panel = QString::fromLatin1(name);
		QAction *before = nullptr;
		bool there = false;
		for (QAction *a : menu->actions()) {
			there = there || a->property("laycuePanel").toString() == panel;
			if (!before && a->property("laycuePanel").toString().compare(panel, Qt::CaseInsensitive) > 0)
				before = a;
		}
		if (there)
			continue;
		auto *action = new QAction(lt("Laycue.Menu.Missing").arg(panel), menu);
		action->setProperty("laycuePanel", panel);
		QObject::connect(action, &QAction::triggered, menu, [panel]() {
			QMessageBox::information(static_cast<QWidget *>(obs_frontend_get_main_window()),
						 lt("Laycue.Menu.Missing").arg(panel),
						 lt("Laycue.Menu.MissingHelp").arg(panel));
		});
		menu->insertAction(before, action);
	}
}

} // namespace

void addToLaycueMenu(QWidget *dockContent, const QString &menuTitle, const QString &itemText)
{
	try {
		auto *dockWidget = dockContent ? qobject_cast<QDockWidget *>(dockContent->parentWidget()) : nullptr;
		auto *window = qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
		if (!dockWidget || !window)
			return;
		dockWidget->setProperty("laycuePackName", itemText); // the panel switcher finds the pack by this
		QMenuBar *bar = window->menuBar();
		if (!bar)
			return;

		QMenu *menu = bar->findChild<QMenu *>(kMenuName, Qt::FindDirectChildrenOnly);
		if (!menu) {
			menu = new QMenu(menuTitle, bar);
			menu->setObjectName(kMenuName);
			QAction *before = nullptr;
			for (QAction *a : bar->actions()) {
				if (a->menu() && a->menu()->objectName() == QLatin1String(kHelpMenuName))
					before = a;
			}
			bar->insertMenu(before, menu); // before Help; at the end if OBS has no Help menu
			// Runs once OBS has loaded every plugin.
			QTimer::singleShot(0, menu, [menu]() { addMissing(menu); });
		}

		// Owned by the dock, so the entry goes away with it.
		auto *action = new QAction(itemText, dockWidget);
		action->setCheckable(true);
		action->setChecked(dockWidget->isVisible());
		QAction *toggle = dockWidget->toggleViewAction(); // the same switch OBS's Docks menu uses
		action->setProperty("laycuePanel", itemText);
		// The menu has closed again by the time this runs, so what it covered does not count as hidden.
		QObject::connect(action, &QAction::triggered, dockWidget, [action, toggle, dockWidget, window]() {
			action->setChecked(dockWidget->isVisible());
			if (inSight(dockWidget)) {
				toggle->trigger();
				return;
			}
			bringForward(dockWidget, window);
		});
		QObject::connect(toggle, &QAction::toggled, action, &QAction::setChecked);

		// Entries stay in alphabetical order whichever plugin loads first.
		QAction *insertBefore = nullptr;
		for (QAction *a : menu->actions()) {
			if (a->property("laycuePanel").toString().compare(itemText, Qt::CaseInsensitive) > 0) {
				insertBefore = a;
				break;
			}
		}
		menu->insertAction(insertBefore, action);
	} catch (...) {
		blog(LOG_ERROR, "Laycue: could not add the Laycue menu");
	}
}

} // namespace laycue::ui
