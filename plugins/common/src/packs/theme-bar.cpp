#include "packs/theme-bar.hpp"

#include "packs/colour-theme.hpp"
#include "packs/pack-link.hpp"
#include "ui/controls.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/text.hpp"
#include "ui/tokens.hpp"

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QLinearGradient>
#include <QPainter>
#include <QRandomGenerator>
#include <QVBoxLayout>

namespace laycue::packs {

using namespace laycue::ui;
using namespace laycue::ui::page;

namespace {

// A colour theme as a round button in its own colours.
class ColourDot : public QAbstractButton {
public:
	ColourDot(const ColourTheme &theme, QWidget *parent) : QAbstractButton(parent), theme_(theme)
	{
		setFixedSize(24, 24);
		setCursor(Qt::PointingHandCursor);
		setFocusPolicy(Qt::TabFocus);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
		QLinearGradient g(r.topLeft(), r.bottomRight());
		g.setColorAt(0.0, QColor::fromRgb(theme_.mid));
		g.setColorAt(1.0, QColor::fromRgb(theme_.deep));
		p.setBrush(g);
		const bool lit = underMouse() || hasFocus();
		p.setPen(QPen(lit ? color::cream : QColor(255, 255, 255, 70), lit ? 2.0 : 1.0));
		p.drawEllipse(r);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor::fromRgb(theme_.accent));
		p.drawEllipse(r.center() + QPointF(4, 4), 3.0, 3.0);
	}
	void enterEvent(QEnterEvent *) override { update(); }
	void leaveEvent(QEvent *) override { update(); }

private:
	ColourTheme theme_;
};

// A small on/off button: filled when on.
class Pill : public QAbstractButton {
public:
	Pill(const QString &text, QWidget *parent) : QAbstractButton(parent)
	{
		setText(text);
		setCheckable(true);
		setFont(uiFont(12, 600));
		setCursor(Qt::PointingHandCursor);
		setFocusPolicy(Qt::TabFocus);
		setAccessibleName(text);
	}
	QSize sizeHint() const override { return {fontMetrics().horizontalAdvance(text()) + 22, 28}; }
	QSize minimumSizeHint() const override { return {fontMetrics().horizontalAdvance(text()) + 10, 28}; }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		if (!isEnabled() && !isChecked())
			p.setOpacity(0.4);
		p.setBrush(isChecked() ? QBrush(color::control) : QBrush(Qt::NoBrush));
		const bool lit = isEnabled() && (underMouse() || hasFocus());
		p.setPen(QPen(isChecked() || lit ? color::cream : QColor(255, 255, 255, 50), 1.0));
		p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 13, 13);
		p.setPen(isChecked() ? color::cream : color::textSecondary);
		p.drawText(rect(), Qt::AlignCenter, text());
	}
	void enterEvent(QEnterEvent *) override { update(); }
	void leaveEvent(QEvent *) override { update(); }
};

} // namespace

ThemeBar::ThemeBar(const char *own, QWidget *parent) : QWidget(parent), own_(QString::fromLatin1(own))
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(size::gapSmall);

	auto *top = new QHBoxLayout();
	top->setSpacing(size::gapSmall);
	auto *random = button(this, lt("Laycue.Theme.Random"), "laycueSecondary");
	random->setToolTip(lt("Laycue.Theme.RandomHint"));
	connect(random, &QAbstractButton::clicked, this, [this]() {
		apply(randomPack(QRandomGenerator::global()->generate(), currentLook()));
		emit changed(lt("Laycue.Theme.Random"));
	});
	top->addWidget(random);
	undo_ = button(this, lt("Laycue.Theme.Undo"), "laycueLink");
	connect(undo_, &QAbstractButton::clicked, this, [this]() {
		undoPack();
		refresh();
	});
	top->addWidget(undo_);
	top->addStretch(1);
	v->addLayout(top);

	auto *dots = new QHBoxLayout();
	dots->setSpacing(2);
	for (const ColourTheme &theme : colourThemes()) {
		auto *dot = new ColourDot(theme, this);
		const QString name = lt(("Laycue.Theme.C." + theme.id).c_str());
		dot->setToolTip(name);
		dot->setAccessibleName(name);
		connect(dot, &QAbstractButton::clicked, this, [this, theme, name]() {
			apply(recolour(currentLook(), theme));
			emit changed(name);
		});
		dots->addWidget(dot);
	}
	dots->addStretch(1);
	v->addLayout(dots);

	auto *label = innerLabel(this, lt("Laycue.Theme.Parts"), 12, 500, color::textTertiary);
	label->setWordWrap(false);
	v->addWidget(label); // above the row, so the row fits in a narrow panel
	auto *pills = new QHBoxLayout();
	pills->setSpacing(4);
	for (const auto &[id, key] :
	     {std::pair("scripture", "Laycue.Theme.Bible"), std::pair("lyrics", "Laycue.Theme.Songs"),
	      std::pair("title", "Laycue.Theme.Names"), std::pair("clock", "Laycue.Theme.Timer")}) {
		auto *pill = new Pill(lt(key), this);
		const QString part = QString::fromLatin1(id);
		pill->setChecked(own_.isEmpty() || part == own_);
		// Ticked after a look was chosen here: that part takes it on right away.
		connect(pill, &QAbstractButton::clicked, this, [this, part](bool on) {
			if (!on || (own_ != QStringLiteral("scripture") && own_ != QStringLiteral("lyrics")))
				return;
			const ThemePack now = currentLook();
			applyPack(spread(own_ == QStringLiteral("lyrics") ? now.lyrics : now.scripture, now), {part});
			refresh();
		});
		pills->addWidget(pill);
		parts_.push_back({part, pill});
	}
	pills->addStretch(1);
	v->addLayout(pills);
	refresh();
}

QStringList ThemeBar::parts() const
{
	QStringList list;
	for (const Part &part : parts_) {
		if (part.pill->isChecked())
			list << part.id;
	}
	return list;
}

QStringList ThemeBar::otherParts() const
{
	QStringList list = parts();
	list.removeAll(own_);
	return list;
}

void ThemeBar::apply(const ThemePack &pack)
{
	applyPack(pack, parts());
	refresh();
}

void ThemeBar::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	refresh();
}

void ThemeBar::refresh()
{
	undo_->setVisible(canUndoPack());
	for (const Part &part : parts_) // the panel's own part always changes; a panel that isn't installed can't
		part.pill->setEnabled(part.id != own_ && isPublished(part.id.toLatin1().constData()));
}

} // namespace laycue::packs
