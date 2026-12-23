#include "ui/controls.hpp"

#include "ui/tokens.hpp"

#include <obs-module.h>

#include <algorithm>

#include <QDynamicPropertyChangeEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

namespace laycue::ui {

// ----- Surface -----

Surface::Surface(int level, QWidget *parent) : QFrame(parent), level_(level)
{
	setAttribute(Qt::WA_StyledBackground, false);
	setPadding(12, 12, 12, 12);
}

void Surface::setPadding(int left, int top, int right, int bottom)
{
	const int m = size::shadowMargin;
	if (layout())
		layout()->setContentsMargins(left + m, top + m, right + m, bottom + m + 2);
	setContentsMargins(0, 0, 0, 0);
	// Remember for layouts assigned later.
	setProperty("padL", left);
	setProperty("padT", top);
	setProperty("padR", right);
	setProperty("padB", bottom);
}

void Surface::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const int m = size::shadowMargin;
	const QRectF body = QRectF(rect()).adjusted(m, m, -m, -m - 2);
	const qreal radius = level_ == 2 ? 16 : 12;

	// Soft shadow: a few faint rounded rectangles, wider and lower each time.
	p.setPen(Qt::NoPen);
	const int layers = level_ == 2 ? 6 : 4;
	for (int i = layers; i >= 1; --i) {
		QColor shadow(0, 0, 0, (level_ == 2 ? 26 : 20) - i * 2);
		p.setBrush(shadow);
		p.drawRoundedRect(body.adjusted(-i, -i + (level_ == 2 ? 3 : 2), i, i + (level_ == 2 ? 4 : 2)),
				  radius + i, radius + i);
	}

	// Surface fill and hairline border.
	const QColor fill = level_ == 2 ? color::stage : color::graphite;
	p.setBrush(fill);
	p.setPen(QPen(QColor(255, 255, 255, level_ == 2 ? 22 : 14), 1));
	p.drawRoundedRect(body, radius, radius);

	// Top highlight: light catching the upper edge.
	QPainterPath clip;
	clip.addRoundedRect(body, radius, radius);
	p.setClipPath(clip);
	p.setPen(QPen(QColor(255, 255, 255, level_ == 2 ? 30 : 18), 1));
	p.drawLine(QPointF(body.left() + radius, body.top() + 0.5), QPointF(body.right() - radius, body.top() + 0.5));
}

// ----- Segmented -----

Segmented::Segmented(QWidget *parent) : QWidget(parent)
{
	setFocusPolicy(Qt::TabFocus);
	setMouseTracking(true);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	setAccessibleName(QStringLiteral("Segmented"));
}

void Segmented::setItems(const QStringList &labels)
{
	labels_ = labels;
	enabled_.clear();
	for (int i = 0; i < labels.size(); ++i)
		enabled_.push_back(true);
	current_ = std::clamp(current_, 0, std::max(0, int(labels.size()) - 1));
	updateGeometry();
	update();
}

void Segmented::setCurrent(int index)
{
	if (index == current_ || index < -1 || index >= labels_.size())
		return;
	current_ = index; // -1 = nothing selected (for rows that share one choice)
	update();
}

void Segmented::setSegmentEnabled(int index, bool enabled)
{
	if (index >= 0 && index < enabled_.size()) {
		enabled_[index] = enabled;
		update();
	}
}

QSize Segmented::sizeHint() const
{
	int width = 8;
	QFontMetrics metrics(uiFont(12, 600));
	for (const QString &label : labels_)
		width += metrics.horizontalAdvance(label) + 28;
	return {width, controlHeight()};
}

QSize Segmented::minimumSizeHint() const
{
	return {std::min(sizeHint().width() * 3 / 4, 200), controlHeight()};
}

int Segmented::controlHeight() const
{
	return property("large").toBool() ? size::touch : size::controlHeight;
}

QRectF Segmented::segmentRect(int index) const
{
	const QRectF track = QRectF(rect()).adjusted(2, 2, -2, -2);
	const int count = std::max(1, static_cast<int>(labels_.size()));
	const qreal each = track.width() / count;
	const QFontMetricsF metrics(labelFont());
	qreal widest = 0, total = 0, before = 0;
	for (int i = 0; i < labels_.size(); ++i) {
		const qreal w = metrics.horizontalAdvance(labels_[i]);
		widest = std::max(widest, w);
		total += w;
		if (i < index)
			before += w;
	}
	if (widest + 8 <= each || index >= labels_.size())
		return QRectF(track.left() + each * index, track.top(), each, track.height());
	// A long word next to short ones in a narrow panel: each gets the room it needs, and the rest is shared.
	const qreal spare = (track.width() - total) / count;
	return QRectF(track.left() + before + spare * index, track.top(),
		      metrics.horizontalAdvance(labels_[index]) + spare, track.height());
}

QFont Segmented::labelFont() const
{
	for (int size = 12; size > 9; --size) {
		const QFontMetricsF metrics(uiFont(size, 600));
		qreal total = 4;
		for (const QString &label : labels_)
			total += metrics.horizontalAdvance(label) + 8;
		if (total <= width())
			return uiFont(size, 600);
	}
	return uiFont(9, 600);
}

int Segmented::segmentAt(const QPoint &pos) const
{
	for (int i = 0; i < labels_.size(); ++i) {
		if (segmentRect(i).contains(pos))
			return i;
	}
	return -1;
}

void Segmented::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF track = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	const qreal radius = size::radius + 1;

	// Sunken track.
	p.setPen(QPen(QColor(255, 255, 255, 12), 1));
	p.setBrush(color::recess);
	p.drawRoundedRect(track, radius, radius);

	for (int i = 0; i < labels_.size(); ++i) {
		const QRectF seg = segmentRect(i).adjusted(1, 1, -1, -1);
		const bool on = i == current_;
		if (on) {
			// Raised selected segment, with a top highlight and a small shadow.
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(0, 0, 0, 90));
			p.drawRoundedRect(seg.adjusted(0, 1.5, 0, 1.5), radius - 2, radius - 2);
			p.setBrush(color::control);
			p.drawRoundedRect(seg, radius - 2, radius - 2);
			p.setPen(QPen(QColor(255, 255, 255, 26), 1));
			p.drawLine(QPointF(seg.left() + radius, seg.top() + 0.5),
				   QPointF(seg.right() - radius, seg.top() + 0.5));
		} else if (i == hovered_ && enabled_[i]) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(255, 255, 255, 10));
			p.drawRoundedRect(seg, radius - 2, radius - 2);
		}
		p.setPen(!enabled_[i] ? color::textDisabled : on ? color::cream : color::textTertiary);
		p.setFont(labelFont());
		p.drawText(seg, Qt::AlignCenter, labels_[i]);
	}

	if (hasFocus()) {
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(color::setup, 2));
		p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), radius, radius);
	}
}

void Segmented::mousePressEvent(QMouseEvent *event)
{
	pressed_ = segmentAt(event->pos());
}

void Segmented::mouseReleaseEvent(QMouseEvent *event)
{
	const int released = segmentAt(event->pos());
	if (released >= 0 && released == pressed_ && enabled_[released] && released != current_) {
		current_ = released;
		update();
		emit changed(current_);
	}
	pressed_ = -1;
}

void Segmented::keyPressEvent(QKeyEvent *event)
{
	int step = 0;
	if (event->key() == Qt::Key_Left)
		step = -1;
	else if (event->key() == Qt::Key_Right)
		step = 1;
	else
		return QWidget::keyPressEvent(event);
	for (int i = current_ + step; i >= 0 && i < labels_.size(); i += step) {
		if (enabled_[i]) {
			current_ = i;
			update();
			emit changed(current_);
			break;
		}
	}
}

void Segmented::mouseMoveEvent(QMouseEvent *event)
{
	const int now = segmentAt(event->pos());
	if (now != hovered_) {
		hovered_ = now;
		update();
	}
}

void Segmented::leaveEvent(QEvent *)
{
	hovered_ = -1;
	update();
}

// ----- RowButton -----

RowButton::RowButton(QWidget *parent) : QWidget(parent)
{
	setFocusPolicy(Qt::TabFocus);
	setMouseTracking(true);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void RowButton::setTitle(const QString &title)
{
	title_ = title;
	setAccessibleName(title_);
	update();
}

void RowButton::setValue(const QString &value)
{
	value_ = value;
	update();
}

// A search result with room to read: the reference on its own line, the passage wrapped under it (three lines
// at most). The layout takes the height from heightForWidth, and the size hint carries the same height so a
// plain box layout (which may not ask for a height-for-width) still gives the row its room.
void RowButton::setBody(const QString &body)
{
	body_ = body.left(200) + (body.size() > 200 ? QStringLiteral("…") : QString());
	QSizePolicy policy = sizePolicy();
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
	updateGeometry(); // the row just grew: ask the layout for the taller height
	update();
}

void RowButton::setOpen(bool open)
{
	open_ = open;
	update();
}

QSize RowButton::sizeHint() const
{
	if (body_.isEmpty())
		return {200, size::controlHeight};
	// The tall height at a typical panel width: the title line, three lines of the passage at most, the padding.
	const QFontMetrics fm(uiFont(12, 500));
	const int wrapWidth = std::max(40, 300 - 24 - 30);
	const QRect wrapped = fm.boundingRect(QRect(0, 0, wrapWidth, 3 * fm.lineSpacing()), Qt::TextWordWrap, body_);
	return {200, 7 + 16 + 3 + std::min(wrapped.height(), 3 * fm.lineSpacing()) + 7};
}

QSize RowButton::minimumSizeHint() const
{
	return {120, size::controlHeight};
}

int RowButton::heightForWidth(int width) const
{
	if (body_.isEmpty())
		return size::controlHeight;
	// The passage wraps under the title, three lines at most; the full text stays with the tool tip.
	const QFontMetrics fm(uiFont(12, 500));
	const int wrapWidth = std::max(40, width - 24 - 30); // the insets the paint file uses, chevron included
	const QRect wrapped = fm.boundingRect(QRect(0, 0, wrapWidth, 3 * fm.lineSpacing()), Qt::TextWordWrap, body_);
	return 7 + 16 + 3 + std::min(wrapped.height(), 3 * fm.lineSpacing()) + 7;
}

void RowButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	const qreal radius = size::radius + 1;
	p.setPen(QPen(QColor(255, 255, 255, 12), 1));
	p.setBrush(pressed_ ? color::control : hovered_ ? QColor(0x14, 0x13, 0x12) : color::recess);
	p.drawRoundedRect(box, radius, radius);

	const int pad = 12;
	QRectF chevron;
	bool tall = false;
	if (!body_.isEmpty()) {
		// A tall search result: the reference on the top line, the passage wrapped beneath it.
		tall = true;
		const QRectF titleLine = box.adjusted(pad, 7, 0, 0).adjusted(0, 0, -(pad + 18), 0);
		const QRectF titleBox(titleLine.left(), titleLine.top(), titleLine.width(), 16.0);
		p.setFont(uiFont(12, 700));
		p.setPen(color::textTertiary);
		p.drawText(titleBox, Qt::AlignLeft | Qt::AlignVCenter, title_);
		p.setFont(uiFont(12, 500));
		p.setPen(color::cream);
		const QRectF bodyBox(titleLine.left(), titleLine.top() + 19.0, titleLine.width(),
				     titleLine.height() - 19.0);
		p.drawText(bodyBox, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, body_);
		chevron = QRectF(box.right() - pad - 10, titleLine.top() + 11.0, 10, 10);
	}
	if (!tall) {
		chevron = QRectF(box.right() - pad - 10, box.center().y() - 5, 10, 10);
		QRectF text = box.adjusted(pad, 0, -(pad + 18), 0);
		p.setFont(uiFont(12, 600));
		p.setPen(color::textTertiary);
		const int titleW = QFontMetrics(uiFont(12, 600)).horizontalAdvance(title_);
		p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, title_);
		if (!value_.isEmpty()) {
			// The value gets what is left of the row and is cut with an ellipsis rather than overlapping.
			QRectF valueBox = text.adjusted(titleW + 10, 0, 0, 0);
			p.setPen(color::cream);
			const QString shown =
				QFontMetrics(uiFont(12, 600)).elidedText(value_, Qt::ElideRight, int(valueBox.width()));
			p.drawText(valueBox, Qt::AlignRight | Qt::AlignVCenter, shown);
		}
	}
	p.setPen(QPen(color::textSecondary, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	QPainterPath path;
	if (open_) { // down
		path.moveTo(chevron.left() + 1, chevron.center().y() - 2);
		path.lineTo(chevron.center().x(), chevron.center().y() + 2.5);
		path.lineTo(chevron.right() - 1, chevron.center().y() - 2);
	} else { // right
		path.moveTo(chevron.center().x() - 2, chevron.top() + 1);
		path.lineTo(chevron.center().x() + 2.5, chevron.center().y());
		path.lineTo(chevron.center().x() - 2, chevron.bottom() - 1);
	}
	p.setBrush(Qt::NoBrush);
	p.drawPath(path);

	if (hasFocus()) {
		p.setPen(QPen(color::setup, 2));
		p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), radius, radius);
	}
}

void RowButton::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		pressed_ = true;
		update();
	}
}

void RowButton::mouseReleaseEvent(QMouseEvent *event)
{
	const bool inside = rect().contains(event->pos());
	const bool was = pressed_;
	pressed_ = false;
	update();
	if (was && inside)
		emit clicked();
}

void RowButton::keyPressEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
		emit clicked();
	else
		QWidget::keyPressEvent(event);
}

void RowButton::enterEvent(QEnterEvent *)
{
	hovered_ = true;
	update();
}

void RowButton::leaveEvent(QEvent *)
{
	hovered_ = false;
	update();
}

// ----- Switch -----

Switch::Switch(QWidget *parent) : QAbstractButton(parent)
{
	setCheckable(true);
	setCursor(Qt::PointingHandCursor);
	setFocusPolicy(Qt::TabFocus);
	setFixedSize(sizeHint());
	animation_.setDuration(120);
	animation_.setEasingCurve(QEasingCurve::OutCubic);
	connect(&animation_, &QVariantAnimation::valueChanged, this,
		[this](const QVariant &value) { setKnob(value.toReal()); });
}

void Switch::setKnob(qreal value)
{
	knob_ = value;
	update();
}

void Switch::setOn(bool on)
{
	animation_.stop();
	QSignalBlocker blocker(this);
	setChecked(on);
	knob_ = on ? 1 : 0;
	update();
}

void Switch::nextCheckState()
{
	QAbstractButton::nextCheckState();
	animation_.stop();
	animation_.setStartValue(knob_);
	animation_.setEndValue(isChecked() ? 1.0 : 0.0);
	animation_.start();
}

void Switch::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF track = QRectF(rect()).adjusted(1, 1, -1, -1);
	const qreal r = track.height() / 2;

	QColor off = color::control;
	QColor on = color::setup;
	auto mix = [](const QColor &a, const QColor &b, qreal t) {
		return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t),
			      int(a.blue() + (b.blue() - a.blue()) * t));
	};
	p.setPen(Qt::NoPen);
	p.setBrush(mix(off, on, knob_));
	p.drawRoundedRect(track, r, r);

	const qreal d = track.height() - 6;
	const qreal x = track.left() + 3 + (track.width() - d - 6) * knob_;
	p.setBrush(QColor(0, 0, 0, 70));
	p.drawEllipse(QRectF(x, track.top() + 3.8, d, d));
	p.setBrush(color::cream);
	p.drawEllipse(QRectF(x, track.top() + 3, d, d));

	if (hasFocus()) {
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(color::setup, 2));
		p.drawRoundedRect(QRectF(rect()).adjusted(0, 0, 0, 0), r + 1, r + 1);
	}
	if (!isEnabled()) {
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 110));
		p.drawRoundedRect(track, r, r);
	}
}

// ----- TipCard -----

TipCard::TipCard(const QString &title, const QString &body, QWidget *parent) : Surface(1, parent)
{
	auto *root = new QHBoxLayout(this);
	setPadding(12, 10, 12, 10);
	root->setSpacing(10);

	auto *dot = new QLabel(this);
	dot->setFixedSize(8, 8);
	dot->setStyleSheet(QStringLiteral("background: %1; border-radius: 4px;").arg(hex(color::setup)));
	root->addWidget(dot, 0, Qt::AlignTop);

	auto *text = new QVBoxLayout();
	text->setSpacing(2);
	auto *heading = new QLabel(title, this);
	heading->setFont(uiFont(13, 700));
	heading->setStyleSheet(labelStyle(color::cream, heading->font()));
	heading->setWordWrap(true); // a long title must wrap, not widen the whole panel
	auto *copy = new QLabel(body, this);
	copy->setFont(uiFont(12, 400));
	copy->setStyleSheet(labelStyle(color::textSecondary, copy->font()));
	copy->setWordWrap(true);
	text->addWidget(heading);
	text->addWidget(copy);
	root->addLayout(text, 1);

	auto *close =
		new ActionButton(QString::fromUtf8(obs_module_text("Laycue.GotIt")), ActionButton::Kind::Link, this);
	connect(close, &QAbstractButton::clicked, this, &TipCard::dismissed);
	root->addWidget(close, 0, Qt::AlignTop);
}

// ----- ActionButton -----

ActionButton::ActionButton(const QString &text, Kind kind, QWidget *parent) : QAbstractButton(parent), kind_(kind)
{
	setText(text);
	setCursor(Qt::PointingHandCursor);
	setFocusPolicy(Qt::TabFocus);
	setAccessibleName(text);
	// Follow the panel's size setting from the moment the button exists.
	for (QWidget *w = parent; w; w = w->parentWidget()) {
		if (w->property("large").isValid()) {
			large_ = w->property("large").toBool();
			break;
		}
	}
	applyHeight();
}

void ActionButton::setLarge(bool large)
{
	large_ = large;
	applyHeight();
}

void ActionButton::setKind(Kind kind)
{
	kind_ = kind;
	update();
}

void ActionButton::applyHeight()
{
	setFixedHeight(large_ ? size::touch : size::controlHeight);
	updateGeometry();
}

bool ActionButton::event(QEvent *event)
{
	if (event->type() == QEvent::DynamicPropertyChange) {
		auto *change = static_cast<QDynamicPropertyChangeEvent *>(event);
		if (change->propertyName() == "large") {
			large_ = property("large").toBool();
			applyHeight();
		}
	}
	return QAbstractButton::event(event);
}

QSize ActionButton::sizeHint() const
{
	const int padding = kind_ == Kind::Link ? 20 : 30;
	return {QFontMetrics(uiFont(13, 600)).horizontalAdvance(text()) + padding,
		large_ ? size::touch : size::controlHeight};
}

void ActionButton::enterEvent(QEnterEvent *event)
{
	hovered_ = true;
	update();
	QAbstractButton::enterEvent(event);
}

void ActionButton::leaveEvent(QEvent *event)
{
	hovered_ = false;
	update();
	QAbstractButton::leaveEvent(event);
}

void ActionButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	if (isDown() && isEnabled()) {
		const QPointF c = box.center();
		box = QRectF(c.x() - box.width() * 0.49, c.y() - box.height() * 0.49, box.width() * 0.98,
			     box.height() * 0.98);
	}

	QColor fill = Qt::transparent;
	QColor border = Qt::transparent;
	QColor text = color::cream;
	switch (kind_) {
	case Kind::Primary:
		fill = hovered_ ? QColor(0xFB, 0xF6, 0xEA) : color::cream;
		text = color::ink;
		break;
	case Kind::Secondary:
	case Kind::Danger:
		fill = hovered_ ? QColor(0x36, 0x34, 0x30) : color::control;
		border = QColor(255, 255, 255, 26);
		text = kind_ == Kind::Danger ? color::live : color::cream;
		break;
	case Kind::Link:
		fill = hovered_ ? QColor(46, 139, 255, 30) : Qt::transparent;
		text = color::setup;
		break;
	}
	if (!isEnabled()) {
		fill = kind_ == Kind::Link ? Qt::transparent : color::graphite;
		border = kind_ == Kind::Link ? Qt::transparent : QColor(255, 255, 255, 10);
		text = color::textDisabled;
	}

	p.setPen(border.alpha() ? QPen(border, 1) : Qt::NoPen);
	p.setBrush(fill);
	p.drawRoundedRect(box, size::radius, size::radius);
	p.setPen(text);
	p.setFont(uiFont(13, 600));
	p.drawText(box, Qt::AlignCenter,
		   QFontMetrics(p.font()).elidedText(this->text(), Qt::ElideRight, int(box.width()) - 12));

	if (hasFocus()) {
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(color::setup, 2));
		p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), size::radius, size::radius);
	}
}

// ----- StageButton -----

StageButton::StageButton(Kind kind, QWidget *parent) : QAbstractButton(parent), kind_(kind)
{
	setCursor(Qt::PointingHandCursor);
	setFocusPolicy(Qt::TabFocus);
	setFixedHeight(size::bigButton);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void StageButton::setTitle(const QString &title)
{
	title_ = title;
	setAccessibleName(title);
	update();
}

void StageButton::setDetail(const QString &detail)
{
	detail_ = detail;
	update();
}

QSize StageButton::sizeHint() const
{
	return {96, size::bigButton};
}

void StageButton::enterEvent(QEnterEvent *event)
{
	hovered_ = true;
	update();
	QAbstractButton::enterEvent(event);
}

void StageButton::leaveEvent(QEvent *event)
{
	hovered_ = false;
	update();
	QAbstractButton::leaveEvent(event);
}

void StageButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	if (isDown() && isEnabled()) {
		const QPointF c = box.center();
		box = QRectF(c.x() - box.width() * 0.49, c.y() - box.height() * 0.49, box.width() * 0.98,
			     box.height() * 0.98);
	}

	const bool goLive = kind_ == Kind::GoLive;
	QColor fill;
	QColor border = Qt::transparent;
	QColor titleColour;
	QColor detailColour;
	if (!isEnabled()) {
		fill = goLive ? color::control : Qt::transparent;
		border = goLive ? Qt::transparent : QColor(255, 255, 255, 14);
		titleColour = detailColour = color::textDisabled;
	} else if (goLive) {
		fill = hovered_ || isDown() ? color::livePressed : color::live;
		titleColour = detailColour = color::ink;
	} else {
		// Cut is an outline: the one filled control on the stage stays Go Live.
		fill = hovered_ ? color::control : Qt::transparent;
		border = color::lineStrong;
		titleColour = color::cream;
		detailColour = color::textSecondary;
	}
	p.setPen(border.alpha() ? QPen(border, 1) : Qt::NoPen);
	p.setBrush(fill);
	p.drawRoundedRect(box, size::radius, size::radius);

	const QRectF top(box.left(), box.top() + 6, box.width(), box.height() / 2 - 4);
	const QRectF bottom(box.left(), box.center().y() + 1, box.width(), box.height() / 2 - 6);
	p.setPen(titleColour);
	p.setFont(uiFont(goLive ? 17 : 15, goLive ? 700 : 600));
	p.drawText(top, Qt::AlignHCenter | Qt::AlignBottom, title_);
	p.setPen(detailColour);
	p.setFont(uiFont(11, 500));
	p.drawText(bottom, Qt::AlignHCenter | Qt::AlignTop,
		   QFontMetrics(p.font()).elidedText(detail_, Qt::ElideRight, int(box.width()) - 12));

	if (hasFocus()) {
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(color::setup, 2));
		p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), size::radius, size::radius);
	}
}

// ----- GearButton -----

GearButton::GearButton(QWidget *parent) : QAbstractButton(parent)
{
	setCursor(Qt::PointingHandCursor);
	setFocusPolicy(Qt::TabFocus);
	setFixedSize(sizeHint());
}

void GearButton::enterEvent(QEnterEvent *event)
{
	hovered_ = true;
	update();
	QAbstractButton::enterEvent(event);
}

void GearButton::leaveEvent(QEvent *event)
{
	hovered_ = false;
	update();
	QAbstractButton::leaveEvent(event);
}

void GearButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
	p.setPen(Qt::NoPen);
	p.setBrush(isDown() ? QColor(255, 255, 255, 26) : hovered_ ? QColor(255, 255, 255, 16) : Qt::transparent);
	p.drawRoundedRect(box, size::radius, size::radius);

	// A ring with eight teeth.
	const QPointF c = box.center();
	QPen pen(hovered_ ? color::cream : color::textSecondary, 2);
	pen.setCapStyle(Qt::RoundCap);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	p.drawEllipse(c, 5.0, 5.0);
	for (int i = 0; i < 8; ++i) {
		p.save();
		p.translate(c);
		p.rotate(i * 45.0);
		p.drawLine(QPointF(0, -7.0), QPointF(0, -9.0));
		p.restore();
	}
	if (hasFocus()) {
		p.setPen(QPen(color::setup, 2));
		p.drawRoundedRect(box, size::radius, size::radius);
	}
}

QLabel *makeChip(QWidget *parent, const QString &text, const QColor &dot)
{
	auto *chip = new QLabel(parent);
	chip->setText(QStringLiteral("<span style=\"color:%1\">●</span>&nbsp;%2").arg(hex(dot), text.toHtmlEscaped()));
	chip->setTextFormat(Qt::RichText);
	chip->setFont(uiFont(11, 600));
	chip->setStyleSheet(QStringLiteral("color: %1; background: %2; border-radius: 10px; padding: 2px 8px; "
					   "font-size: 11px; font-weight: 600;")
				    .arg(hex(color::cream), hex(color::recess)));
	return chip;
}

} // namespace laycue::ui
