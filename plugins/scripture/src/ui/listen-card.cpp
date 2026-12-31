#include "ui/listen-card.hpp"

#include "ui/controls.hpp"
#include "ui/text.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/tokens.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace laycue::scripture {

using namespace laycue::ui;
using namespace laycue::ui::page;

ListenCard::ListenCard(SoundSource source, QWidget *parent) : QWidget(parent), source_(std::move(source))
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(4);
	auto *head = new QHBoxLayout();
	head->setSpacing(size::gapSmall);
	auto *words = new QVBoxLayout();
	words->setSpacing(0);
	auto *title = innerLabel(this, lt("Laycue.Scripture.Listen"), 13, 600, color::cream);
	title->setWordWrap(false);
	words->addWidget(title);
	status_ = innerLabel(this, QString(), 12, 500, color::textTertiary);
	words->addWidget(status_);
	head->addLayout(words, 1);
	switch_ = new Switch(this);
	switch_->setAccessibleName(lt("Laycue.Scripture.Listen"));
	connect(switch_, &QAbstractButton::toggled, this, &ListenCard::switched);
	head->addWidget(switch_, 0, Qt::AlignVCenter);
	v->addLayout(head);

	sourceRow_ = new RowButton(this);
	sourceRow_->setTitle(lt("Laycue.Scripture.ListenFrom"));
	sourceRow_->setOpen(true);
	connect(sourceRow_, &RowButton::clicked, this, [this]() { chooseSource(); });
	v->addWidget(sourceRow_);
	heard_ = innerLabel(this, QString(), 12, 400, color::textTertiary);
	heard_->setWordWrap(false);
	heard_->setMinimumWidth(1); // never makes the panel wider
	heard_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	heard_->setToolTip(lt("Laycue.Scripture.ListenHeardTip"));
	v->addWidget(heard_);
	box_ = new QWidget(this);
	verses_ = new QVBoxLayout(box_);
	verses_->setContentsMargins(0, 0, 0, 0);
	verses_->setSpacing(4);
	v->addWidget(box_);

	connect(&listener_, &VerseListener::stateChanged, this, &ListenCard::refresh);
	connect(&listener_, &VerseListener::suggestionsChanged, this, &ListenCard::rebuild);
	connect(&listener_, &VerseListener::wordsChanged, this, &ListenCard::showWords);
	listener_.setSource(source_);
	refresh();
	rebuild();
}

// The end of what was said last, on one line.
void ListenCard::showWords()
{
	const QString words = QString::fromStdString(listener_.words());
	heard_->setText(words.isEmpty() ? QStringLiteral(" ")
					: heard_->fontMetrics().elidedText(words, Qt::ElideLeft, heard_->width()));
}

void ListenCard::setBible(std::shared_ptr<const Bible> bible)
{
	bible_ = bible;
	listener_.setBible(std::move(bible));
	rebuild();
}

void ListenCard::shown(const Reference &ref)
{
	listener_.shown(ref);
}

void ListenCard::switched(bool on)
{
	if (!on) {
		listener_.stop();
		return;
	}
	if (source_.uuid.empty() && !chooseSource()) {
		switch_->setOn(false);
		return;
	}
	listener_.start();
	refresh();
}

bool ListenCard::chooseSource()
{
	const std::vector<SoundSource> all = soundSources();
	if (all.empty()) {
		status_->setText(lt("Laycue.Scripture.ListenNone"));
		return false;
	}
	SoundSource chosen;
	if (all.size() == 1 && source_.uuid.empty()) {
		chosen = all.front();
	} else {
		QMenu menu(this);
		menu.addAction(lt("Laycue.Scripture.ListenPick"))->setEnabled(false);
		menu.addSeparator();
		for (size_t i = 0; i < all.size(); ++i) {
			QAction *a = menu.addAction(QString::fromStdString(all[i].name).replace("&", "&&"));
			a->setData(int(i));
			a->setCheckable(true);
			a->setChecked(all[i].uuid == source_.uuid);
		}
		QWidget *under = sourceRow_->isVisible() ? static_cast<QWidget *>(sourceRow_) : this;
		QAction *picked = menu.exec(under->mapToGlobal(QPoint(0, under->height())));
		if (!picked)
			return false;
		chosen = all[size_t(picked->data().toInt())];
	}
	source_ = chosen;
	listener_.setSource(source_);
	emit sourceChosen(source_);
	refresh();
	return true;
}

void ListenCard::refresh()
{
	using State = VerseListener::State;
	const State state = listener_.state();
	const char *text = "Laycue.Scripture.ListenOff";
	QColor colour = color::textTertiary;
	switch (state) {
	case State::Off:
		break;
	case State::Starting:
		text = "Laycue.Scripture.ListenStarting";
		break;
	case State::Listening:
		text = "Laycue.Scripture.ListenOn";
		colour = color::next;
		break;
	case State::Quiet:
		text = "Laycue.Scripture.ListenQuiet";
		colour = color::overlay;
		break;
	case State::Muted:
		text = "Laycue.Scripture.ListenMuted";
		colour = color::overlay;
		break;
	case State::NoSource:
		text = "Laycue.Scripture.ListenNoSource";
		colour = color::overlay;
		break;
	case State::Behind:
		text = "Laycue.Scripture.ListenBehind";
		colour = color::overlay;
		break;
	case State::Failed:
		text = "Laycue.Scripture.ListenFailed";
		colour = color::overlay;
		break;
	}
	status_->setText(lt(text));
	status_->setStyleSheet(labelStyle(colour, status_->font()));
	if (switch_->isChecked() != listener_.on()) {
		const QSignalBlocker quiet(switch_);
		switch_->setOn(listener_.on());
	}
	sourceRow_->setValue(source_.name.empty() ? lt("Laycue.Scripture.ListenChoose")
						  : QString::fromStdString(source_.name));
	sourceRow_->setVisible(listener_.on());
	heard_->setVisible(listener_.on());
}

void ListenCard::rebuild()
{
	clear(verses_);
	const std::vector<Reference> all = listener_.suggestions();
	for (const Reference &ref : all) {
		auto *row = new RowButton(box_);
		QString title = QString::fromStdString(referenceLabel(ref));
		const QString verse = bible_ ? QString::fromStdString(
						       bible_->verse(ref.book, ref.chapter, std::max(1, ref.verseFrom)))
					     : QString();
		row->setTitle(title + QStringLiteral("  ") + verse);
		row->setAccessibleName(lt("Laycue.Scripture.ListenShow").arg(title));
		row->setToolTip(verse);
		connect(row, &RowButton::clicked, this, [this, ref]() { choose(ref); });
		verses_->addWidget(row);
	}
	box_->setVisible(!all.empty());
}

void ListenCard::choose(const Reference &ref)
{
	const Reference picked = ref; // the row that holds it goes away
	listener_.remove(picked);
	emit verseChosen(picked);
}

void ListenCard::chooseNewest()
{
	const std::vector<Reference> all = listener_.suggestions();
	if (!all.empty())
		choose(all.front());
}

} // namespace laycue::scripture
