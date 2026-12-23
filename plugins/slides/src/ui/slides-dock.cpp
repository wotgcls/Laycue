#include "ui/slides-dock.hpp"

#include "obs/picture-source.hpp"
#include "obs/scene-presence.hpp"
#include "obs/service-graphics.hpp"
#include "slides/slide-control.hpp"
#include "ui/controls.hpp"
#include "ui/graphics-page.hpp"
#include "ui/look-gallery.hpp"
#include "ui/pack-switcher.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/presence-text.hpp"
#include "ui/stage-splitter.hpp"
#include "ui/style.hpp"
#include "ui/text.hpp"
#include "ui/toast.hpp"
#include "ui/tokens.hpp"

#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QScrollArea>
#include <QShortcut>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace laycue::present {

using namespace laycue::ui;
using namespace laycue::ui::page;

namespace {

QImage thumbnail(const std::string &path, const QSize &size)
{
	QImageReader reader(QString::fromStdString(path));
	const QSize full = reader.size();
	if (full.isValid())
		reader.setScaledSize(full.scaled(size, Qt::KeepAspectRatioByExpanding));
	const QImage image = reader.read();
	return image.copy(
		QRect(QPoint((image.width() - size.width()) / 2, (image.height() - size.height()) / 2), size));
}

} // namespace

SlidesDock::SlidesDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("LaycueSlidesDock");
	setMinimumWidth(280);
	setAcceptDrops(true); // drop a PowerPoint, pictures or a logo on the panel
	setFocusPolicy(Qt::StrongFocus);
	// Arrows, and the Page keys a presentation clicker sends.
	for (const auto &[key, direction] : {std::make_pair(Qt::Key_Right, 1), std::make_pair(Qt::Key_Left, -1),
					     std::make_pair(Qt::Key_PageDown, 1), std::make_pair(Qt::Key_PageUp, -1)}) {
		auto *shortcut = new QShortcut(QKeySequence(key), this);
		shortcut->setContext(Qt::WidgetWithChildrenShortcut);
		const int d = direction;
		connect(shortcut, &QShortcut::activated, this, [this, d]() { step(d); });
	}
	loadBrandFonts();
	settings_ = loadSettings();
	decks_ = loadDecks();

	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *content = new QWidget(this);
	content->setObjectName("LaycueContent");
	content->setAttribute(Qt::WA_StyledBackground, true);
	content->setStyleSheet(panelStyleSheet());
	outer->addWidget(content);
	auto *v = new QVBoxLayout(content);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(0);
	v->addWidget(packHeader(content));
	graphics_ = new GraphicsPage(content);
	connect(graphics_, &GraphicsPage::message, this, &SlidesDock::toast);
	v->addWidget(panelPages({{lt("Laycue.Present.Slides"), buildSlides(content)},
				 {lt("Laycue.Present.Graphics"), graphics_}},
				buildFooter(content), content),
		     1);
	toast_ = innerLabel(content, QString(), 12, 500, color::cream);
	toast_->setStyleSheet(
		QStringLiteral("background: %1; color: %2; border-radius: 12px; padding: 8px 14px; margin: 4px 8px;")
			.arg(hex(color::control), hex(color::cream)));
	toast_->setAlignment(Qt::AlignCenter);
	toast_->hide();

	connect(&import_, &DeckImport::progress, this, [this](int done, int total) {
		working_->setText(total > 0 ? lt("Laycue.Present.Working").arg(std::min(done + 1, total)).arg(total)
					    : lt("Laycue.Present.WorkingUnknown").arg(done + 1));
		working_->show();
	});
	connect(&import_, &DeckImport::ready, this, [this](const Deck &made) {
		working_->hide();
		decks_.insert(decks_.begin(), made);
		openDeck(made.id, 0);
		toast(lt("Laycue.Present.Ready").arg(QString::fromStdString(made.title)).arg(int(made.slides.size())));
	});
	connect(&import_, &DeckImport::failed, this, [this](const QString &key) {
		working_->hide();
		toast(lt(key.toLatin1().constData()));
	});

	toastTimer_.setSingleShot(true);
	connect(&toastTimer_, &QTimer::timeout, this, [this]() { toast_->hide(); });
	pollTimer_.setInterval(1000);
	connect(&pollTimer_, &QTimer::timeout, this, &SlidesDock::updateStatus);
	pollTimer_.start();
	openDeck(settings_.deck, settings_.slide);
	updateStatus();
}

SlidesDock::~SlidesDock() = default;

QWidget *SlidesDock::buildSlides(QWidget *parent)
{
	auto *page = new QWidget(parent);
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(8, 8, 8, 8);
	v->setSpacing(size::gapSmall + 2);

	auto *header = new QHBoxLayout();
	header->setSpacing(size::gapSmall);
	presence_ = innerLabel(page, QString(), 12, 500, color::textTertiary);
	header->addWidget(presence_, 1);
	status_ = innerLabel(page, QString(), 12, 600, color::textTertiary);
	status_->setWordWrap(false);
	header->addWidget(status_);
	v->addLayout(header);

	auto *welcome = new Surface(2, page);
	auto *w = new QVBoxLayout(welcome);
	welcome->setPadding(16, 14, 16, 16);
	w->setSpacing(size::gap);
	w->addWidget(innerLabel(welcome, lt("Laycue.Present.WelcomeTitle"), 17, 700, color::cream));
	w->addWidget(innerLabel(welcome, lt("Laycue.Present.WelcomeText"), 13, 400, color::textSecondary));
	auto *first = button(welcome, lt("Laycue.Present.OpenSlides"), "laycuePrimary");
	first->setMinimumHeight(size::touch);
	connect(first, &QAbstractButton::clicked, this, &SlidesDock::chooseFiles);
	w->addWidget(first);
	welcome_ = welcome;
	v->addWidget(welcome);

	working_ = innerLabel(page, QString(), 13, 600, color::overlay);
	working_->hide();
	v->addWidget(working_);

	open_ = new QWidget(page);
	auto *o = new QVBoxLayout(open_);
	o->setContentsMargins(0, 0, 0, 0);
	o->setSpacing(size::gapSmall);
	deckRow_ = new RowButton(open_);
	connect(deckRow_, &RowButton::clicked, this, &SlidesDock::pickDeck);
	o->addWidget(deckRow_);
	auto *scroll = new QScrollArea(open_);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->viewport()->setAutoFillBackground(false);
	scroll->setMinimumHeight(150);
	auto *host = new QWidget(scroll);
	auto *h = new QVBoxLayout(host);
	h->setContentsMargins(0, 0, 4, 0);
	gallery_ = new LookGallery(130, 16.0 / 9.0, host);
	h->addWidget(gallery_);
	h->addStretch(1);
	scroll->setWidget(host);
	connect(gallery_, &LookGallery::chosen, this, [this](const QString &id) { select(id.toInt()); });
	connect(gallery_, &LookGallery::opened, this, [this](const QString &) {
		if (!shown_)
			toggleShown(); // a double click puts it straight on screen
	});
	o->addWidget(scroll, 1);
	v->addWidget(open_, 1);
	v->addStretch(0);
	return page;
}

QWidget *SlidesDock::buildFooter(QWidget *parent)
{
	auto *footer = new QWidget(parent);
	auto *row = new QHBoxLayout(footer);
	row->setContentsMargins(size::margin, 6, size::margin, 10);
	row->setSpacing(size::gapSmall);
	auto *previous = button(footer, QStringLiteral("◀"), "laycueSecondary");
	previous->setAccessibleName(lt("Laycue.Present.Previous"));
	previous->setToolTip(lt("Laycue.Present.Previous"));
	connect(previous, &QAbstractButton::clicked, this, [this]() { step(-1); });
	row->addWidget(previous);
	showButton_ = button(footer, lt("Laycue.Present.Show"), "laycuePrimary");
	showButton_->setMinimumHeight(size::touch);
	connect(showButton_, &QAbstractButton::clicked, this, &SlidesDock::toggleShown);
	row->addWidget(showButton_, 1);
	auto *next = button(footer, QStringLiteral("▶"), "laycueSecondary");
	next->setAccessibleName(lt("Laycue.Present.Next"));
	next->setToolTip(lt("Laycue.Present.Next"));
	connect(next, &QAbstractButton::clicked, this, [this]() { step(1); });
	row->addWidget(next);
	return footer;
}

const Deck *SlidesDock::deck() const
{
	for (const Deck &d : decks_) {
		if (d.id == settings_.deck)
			return &d;
	}
	return nullptr;
}

void SlidesDock::chooseFiles()
{
	openFiles(QFileDialog::getOpenFileNames(this, lt("Laycue.Present.OpenSlides"), QString(),
						lt("Laycue.Present.SlideFiles")));
}

void SlidesDock::openFiles(const QStringList &files)
{
	if (files.isEmpty())
		return;
	if (import_.busy())
		toast(lt("Laycue.Present.Busy"));
	else
		import_.open(files);
}

void SlidesDock::pickDeck()
{
	QMenu menu(this);
	for (const Deck &d : decks_) {
		QAction *a =
			menu.addAction(QString::fromStdString(d.title).replace(QLatin1Char('&'), QStringLiteral("&&")));
		a->setCheckable(true);
		a->setChecked(d.id == settings_.deck);
		const std::string id = d.id;
		connect(a, &QAction::triggered, this, [this, id]() { openDeck(id, 0); });
	}
	menu.addSeparator();
	menu.addAction(lt("Laycue.Present.OpenSlides"), this, &SlidesDock::chooseFiles);
	menu.addAction(lt("Laycue.Present.RemoveDeck"), this, &SlidesDock::removeDeck);
	menu.exec(deckRow_->mapToGlobal(QPoint(0, deckRow_->height())));
}

// Opening another set readies its slide; what viewers see changes only when a slide is clicked or shown.
void SlidesDock::openDeck(const std::string &id, int slide)
{
	settings_.deck = id;
	const Deck *d = deck();
	if (!d && !decks_.empty()) {
		settings_.deck = decks_.front().id;
		d = &decks_.front();
		slide = 0;
	}
	slide_ = d ? std::clamp(slide, 0, int(d->slides.size()) - 1) : -1;
	settings_.slide = slide_;
	saveSettings(settings_);
	refreshDeck();
}

void SlidesDock::removeDeck()
{
	const Deck *d = deck();
	if (!d || QMessageBox::question(this, lt("Laycue.Present.RemoveDeck"),
					lt("Laycue.Present.RemoveDeckAsk").arg(QString::fromStdString(d->title))) !=
			  QMessageBox::Yes)
		return;
	const std::string id = d->id;
	if (shown_)
		toggleShown();
	deleteDeck(id);
	decks_.erase(std::remove_if(decks_.begin(), decks_.end(), [&](const Deck &x) { return x.id == id; }),
		     decks_.end());
	openDeck(std::string(), 0);
}

void SlidesDock::refreshDeck()
{
	const Deck *d = deck();
	welcome_->setVisible(!d);
	open_->setVisible(d != nullptr);
	if (!d) {
		gallery_->setItems({});
		return;
	}
	deckRow_->setTitle(QString::fromStdString(d->title));
	QList<LookGallery::Item> items;
	for (size_t i = 0; i < d->slides.size(); ++i) {
		const std::string path = d->slides[i];
		items.append({QString::number(i), QString::number(i + 1), QString(), [path](const QSize &size) {
				      return thumbnail(path, size);
			      }});
	}
	gallery_->setItems(items);
	gallery_->setCurrent(QString::number(slide_));
	updateStatus();
}

void SlidesDock::select(int slide)
{
	const Deck *d = deck();
	if (!d || slide < 0 || slide >= int(d->slides.size()))
		return;
	slide_ = slide;
	settings_.slide = slide;
	saveSettings(settings_);
	gallery_->setCurrent(QString::number(slide));
	// Keep it, and a little of its neighbours, in view.
	for (QWidget *w = gallery_->parentWidget(); w; w = w->parentWidget()) {
		if (auto *scroll = qobject_cast<QScrollArea *>(w)) {
			const QRect where = gallery_->currentRect();
			scroll->ensureVisible(where.center().x(), where.center().y(), 0, where.height() / 2 + 20);
			break;
		}
	}
	push();
	updateStatus();
}

void SlidesDock::step(int direction)
{
	const Deck *d = deck();
	if (d)
		select(stepSlide(slide_, int(d->slides.size()), direction));
}

void SlidesDock::push()
{
	const Deck *d = deck();
	if (!sourceName_.empty() && d && slide_ >= 0)
		sendPicture(sourceName_, d->slides[size_t(slide_)], shown_);
}

void SlidesDock::toggleShown()
{
	if (!shown_) {
		if (!deck())
			return;
		std::string error;
		const bool isNew = slides::sourcesOf(kSlidesSourceId).empty();
		sourceName_ = slides::ensureSource(kSlidesSourceId, "Laycue Slides", error);
		if (sourceName_.empty()) {
			toast(lt("Laycue.Present.NoScene"));
			return;
		}
		const ScenePresence before = presenceOf(sourceName_);
		if (!before.inProgramScene)
			bringToLiveScene(sourceName_);
		if (isNew || !before.inProgramScene)
			tuckUnderWords(sourceName_, true); // a verse, a name or the logo stays on top of the slide
	}
	shown_ = !shown_;
	if (deck())
		push();
	else if (!sourceName_.empty())
		sendPicture(sourceName_, std::string(), false);
	updateStatus();
}

void SlidesDock::updateStatus()
{
	const std::vector<std::string> sources = slides::sourcesOf(kSlidesSourceId);
	sourceName_ = sources.empty() ? std::string() : sources.front();
	shown_ = !sourceName_.empty() && slides::isShown(sourceName_);
	bool live = false;
	if (sourceName_.empty()) {
		presence_->setText(deck() ? lt("Laycue.Present.NoLayerYet") : QString());
	} else {
		presence_->setText(presenceText(presenceOf(sourceName_), live, shown_));
	}
	presence_->setVisible(!presence_->text().isEmpty());
	const bool onAir = shown_ && live;
	const Deck *d = deck();
	status_->setText(!d      ? QString()
			 : onAir ? lt("Laycue.Present.OnScreen")
				 : lt("Laycue.Present.SlideOf").arg(slide_ + 1).arg(int(d->slides.size())));
	status_->setStyleSheet(labelStyle(onAir ? color::live : color::textTertiary, status_->font()));
	showButton_->setText(shown_ ? lt("Laycue.Present.Hide") : lt("Laycue.Present.Show"));
	showButton_->setEnabled(d || shown_);
	showButton_->setKind(shown_ ? ActionButton::Kind::Secondary : ActionButton::Kind::Primary);
	if (d)
		deckRow_->setValue(lt("Laycue.Present.SlideOf").arg(slide_ + 1).arg(int(d->slides.size())));
}

void SlidesDock::runHotkey(int index)
{
	if (index == 0)
		toggleShown();
	else
		step(index == 1 ? 1 : -1);
}

void SlidesDock::bringForward()
{
	for (QWidget *host = parentWidget(); host; host = host->parentWidget()) {
		if (auto *floating = qobject_cast<QDockWidget *>(host)) {
			floating->show();
			floating->raise();
			break;
		}
	}
	show();
	raise();
	activateWindow();
	gallery_->setFocus();
}

void SlidesDock::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasUrls())
		event->acceptProposedAction();
}

void SlidesDock::dropEvent(QDropEvent *event)
{
	QStringList files, moving;
	for (const QUrl &url : event->mimeData()->urls()) {
		if (url.isLocalFile())
			(GraphicsPage::accepts(url.toLocalFile()) ? moving : files) << url.toLocalFile();
	}
	event->acceptProposedAction();
	// On the Graphics page a picture is a graphic; on the Slides page it is a slide.
	if (graphics_->isVisible())
		moving += files;
	else
		openFiles(files);
	if (!moving.isEmpty())
		graphics_->add(moving);
}

void SlidesDock::toast(const QString &text)
{
	floatToast(toast_, text);
	toastTimer_.start(2600 + 45 * int(text.length()));
}

} // namespace laycue::present
