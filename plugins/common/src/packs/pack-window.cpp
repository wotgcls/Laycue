#include "packs/pack-window.hpp"

#include "packs/pack-file.hpp"
#include "packs/pack-link.hpp"
#include "packs/theme-bar.hpp"
#include "slides/slide-preview.hpp"
#include "slides/slide-render.hpp"
#include "ui/controls.hpp"
#include "ui/look-gallery.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/style.hpp"
#include "ui/text.hpp"
#include "ui/tokens.hpp"

#include <obs-frontend-api.h>

#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QScrollArea>
#include <QVBoxLayout>

namespace laycue::packs {

using namespace laycue::ui;
using namespace laycue::ui::page;

namespace {

constexpr const char *kMore = "download:";

// The verse look with the song look under it: what the service will look like.
QImage packPicture(const ThemePack &pack, const QSize &size)
{
	QImage image(size, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	const int gap = std::max(2, size.height() / 90);
	const int half = (size.height() - gap) / 2;
	QPainter p(&image);
	p.drawImage(QPoint(0, 0), slides::previewSlide(pack.scripture, lt("Laycue.Packs.SampleVerse"),
						       lt("Laycue.Packs.SampleReference"), QSize(size.width(), half)));
	p.drawImage(QPoint(0, half + gap),
		    slides::previewSlide(pack.lyrics, lt("Laycue.Packs.SampleSong").replace("\\n", "\n"), QString(),
					 QSize(size.width(), half)));
	return image;
}

} // namespace

PackWindow::PackWindow(QWidget *parent) : QDialog(parent), catalog_(this)
{
	setWindowTitle(lt("Laycue.Packs.Title"));
	setAttribute(Qt::WA_DeleteOnClose);
	resize(880, 680);
	slides::loadSlideFonts();
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *content = new QWidget(this);
	content->setObjectName("LaycueContent");
	content->setAttribute(Qt::WA_StyledBackground, true);
	content->setStyleSheet(panelStyleSheet());
	outer->addWidget(content);
	auto *v = new QVBoxLayout(content);
	v->setContentsMargins(20, 16, 20, 16);
	v->setSpacing(size::gap);

	v->addWidget(innerLabel(content, lt("Laycue.Packs.Title"), 20, 700, color::cream));
	auto *top = new QHBoxLayout();
	top->setSpacing(size::gapSmall);
	auto *note = innerLabel(content, lt("Laycue.Packs.Intro"), 13, 400, color::textSecondary);
	note->setWordWrap(true);
	top->addWidget(note, 1);
	const auto add = [&](const char *key, void (PackWindow::*action)()) {
		auto *b = button(content, lt(key), "laycueSecondary");
		connect(b, &QAbstractButton::clicked, this, action);
		top->addWidget(b, 0, Qt::AlignTop);
	};
	add("Laycue.Packs.More", &PackWindow::getMore);
	add("Laycue.Packs.Open", &PackWindow::openFile);
	add("Laycue.Packs.SaveMine", &PackWindow::saveMine);
	v->addLayout(top);

	bar_ = new ThemeBar("", content);
	connect(bar_, &ThemeBar::changed, this,
		[this](const QString &what) { say(lt("Laycue.Packs.InUse").arg(what)); });
	v->addWidget(bar_);

	gallery_ = new LookGallery(250, 8.0 / 9.0);
	connect(gallery_, &LookGallery::chosen, this, &PackWindow::selectionChanged);
	connect(gallery_, &LookGallery::opened, this, &PackWindow::use);
	auto *scroll = new QScrollArea(content);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setWidget(gallery_);
	scroll->viewport()->setAutoFillBackground(false);
	v->addWidget(scroll, 1);

	auto *bottom = new QHBoxLayout();
	bottom->setSpacing(size::gapSmall);
	message_ = innerLabel(content, QString(), 12, 500, color::textSecondary);
	message_->setWordWrap(true);
	bottom->addWidget(message_, 1);
	remove_ = button(content, lt("Laycue.Packs.Remove"), "laycueDanger");
	connect(remove_, &QAbstractButton::clicked, this, &PackWindow::removeSelected);
	bottom->addWidget(remove_);
	share_ = button(content, lt("Laycue.Packs.Share"), "laycueSecondary");
	connect(share_, &QAbstractButton::clicked, this, &PackWindow::share);
	bottom->addWidget(share_);
	use_ = button(content, lt("Laycue.Packs.Use"), "laycuePrimary");
	use_->setMinimumHeight(size::touch);
	use_->setMinimumWidth(170);
	connect(use_, &QAbstractButton::clicked, this, &PackWindow::use);
	bottom->addWidget(use_);
	v->addLayout(bottom);
	reload(std::string());
}

void PackWindow::reload(const std::string &select)
{
	packs_ = allPacks();
	QList<LookGallery::Item> items;
	for (const ThemePack &pack : packs_)
		items.append({QString::fromStdString(pack.id), QString::fromStdString(pack.name),
			      QString::fromStdString(pack.note), [pack](const QSize &size) {
				      return packPicture(pack, size);
			      }});
	for (const CatalogEntry &entry : more_) {
		bool have = false;
		for (const ThemePack &pack : packs_)
			have = have || pack.id == entry.preview.id;
		if (have)
			continue;
		const ThemePack pack = entry.preview;
		items.append({QLatin1String(kMore) + QString::fromStdString(pack.id),
			      lt("Laycue.Packs.New").arg(QString::fromStdString(pack.name)),
			      QString::fromStdString(pack.note), [pack](const QSize &size) {
				      return packPicture(pack, size);
			      }});
	}
	const QString before = gallery_->current();
	gallery_->setItems(items);
	gallery_->setCurrent(!select.empty()     ? QString::fromStdString(select)
			     : !before.isEmpty() ? before
			     : packs_.empty()    ? QString()
						 : QString::fromStdString(packs_.front().id));
	selectionChanged();
}

const ThemePack *PackWindow::selected() const
{
	for (const ThemePack &pack : packs_) {
		if (QString::fromStdString(pack.id) == gallery_->current())
			return &pack;
	}
	return nullptr;
}

int PackWindow::selectedDownload() const
{
	for (size_t i = 0; i < more_.size(); ++i) {
		if (gallery_->current() == QLatin1String(kMore) + QString::fromStdString(more_[i].preview.id))
			return int(i);
	}
	return -1;
}

void PackWindow::selectionChanged()
{
	const ThemePack *pack = selected();
	const bool download = selectedDownload() >= 0;
	use_->setText(lt(download ? "Laycue.Packs.Download" : "Laycue.Packs.Use"));
	use_->setEnabled(pack || download);
	share_->setVisible(pack != nullptr);
	remove_->setVisible(pack && isInstalled(pack->id));
}

void PackWindow::use()
{
	const int download = selectedDownload();
	if (download >= 0) {
		say(lt("Laycue.Packs.Downloading"));
		catalog_.download(more_[size_t(download)], [this](const std::string &id, const QString &error) {
			if (id.empty()) {
				say(error);
				return;
			}
			reload(id);
			say(lt("Laycue.Packs.Downloaded"));
		});
		return;
	}
	if (const ThemePack *pack = selected()) {
		const ThemePack chosen = *pack;
		bar_->apply(chosen);
		say(lt("Laycue.Packs.InUse").arg(QString::fromStdString(chosen.name)));
	}
}

void PackWindow::saveMine()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, lt("Laycue.Packs.SaveMine"), lt("Laycue.Packs.NameIt"),
						   QLineEdit::Normal, QString(), &ok)
				     .trimmed();
	if (!ok || name.isEmpty())
		return;
	ThemePack pack = currentLook();
	pack.name = name.toStdString();
	pack.id = "my-" + idFromName(pack.name);
	pack.note = lt("Laycue.Packs.MineNote").toStdString();
	pack.author.clear();
	QString error;
	const std::string id = installPackJson(toJson(pack, true), error);
	if (id.empty()) {
		say(error);
		return;
	}
	reload(id);
	say(lt("Laycue.Packs.Saved").arg(name));
}

void PackWindow::openFile()
{
	const QString file =
		QFileDialog::getOpenFileName(this, lt("Laycue.Packs.Open"), QString(), lt("Laycue.Packs.Files"));
	if (file.isEmpty())
		return;
	QString error;
	const std::string id = installPackFile(file, error);
	if (id.empty()) {
		say(error);
		return;
	}
	reload(id);
	say(lt("Laycue.Packs.Downloaded"));
}

void PackWindow::getMore()
{
	say(lt("Laycue.Packs.Looking"));
	catalog_.fetch([this](const std::vector<CatalogEntry> &entries, const QString &error) {
		more_ = entries;
		int fresh = 0;
		for (const CatalogEntry &entry : entries) {
			bool have = false;
			for (const ThemePack &pack : packs_)
				have = have || pack.id == entry.preview.id;
			fresh += have ? 0 : 1;
		}
		reload(std::string());
		say(!error.isEmpty() ? error
		    : fresh == 0     ? lt("Laycue.Packs.HaveAll")
				     : lt("Laycue.Packs.Found").arg(fresh));
	});
}

void PackWindow::share()
{
	const ThemePack *pack = selected();
	if (!pack)
		return;
	const ThemePack chosen = *pack;
	QString fileName = QString::fromStdString(chosen.id);
	if (fileName.startsWith(QStringLiteral("my-")))
		fileName.remove(0, 3); // "my-" only tells own looks apart inside Laycue
	QString file = QFileDialog::getSaveFileName(this, lt("Laycue.Packs.Share"),
						    fileName + QStringLiteral(".laycuepack"), lt("Laycue.Packs.Files"));
	if (file.isEmpty())
		return;
	if (!file.endsWith(QStringLiteral(".laycuepack")))
		file += QStringLiteral(".laycuepack");
	QString error;
	say(exportPack(chosen, file, error) ? lt("Laycue.Packs.Shared") : error);
}

void PackWindow::removeSelected()
{
	const ThemePack *pack = selected();
	if (!pack)
		return;
	const std::string id = pack->id;
	if (QMessageBox::question(this, lt("Laycue.Packs.Remove"),
				  lt("Laycue.Packs.RemoveAsk").arg(QString::fromStdString(pack->name))) !=
	    QMessageBox::Yes)
		return;
	removePack(id);
	gallery_->setCurrent(QString());
	reload(std::string());
	say(lt("Laycue.Packs.Removed"));
}

void PackWindow::say(const QString &text)
{
	message_->setText(text);
}

void openPackWindow()
{
	static QPointer<PackWindow> window; // the main window owns it; this only remembers that it is open
	if (!window)
		window = new PackWindow(static_cast<QWidget *>(obs_frontend_get_main_window()));
	window->show();
	window->raise();
	window->activateWindow();
}

} // namespace laycue::packs
