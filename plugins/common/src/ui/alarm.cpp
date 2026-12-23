#include "ui/alarm.hpp"

#include "ui/tokens.hpp"

#include <obs-frontend-api.h>

#include <QDynamicPropertyChangeEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QVariant>
#include <QWidget>

namespace laycue::ui {

namespace {

constexpr const char *kProperty = "laycueAlarm";

QWidget *mainWindow()
{
	return static_cast<QWidget *>(obs_frontend_get_main_window());
}

class AlarmStrip : public QWidget {
public:
	explicit AlarmStrip(QWidget *parent) : QWidget(parent)
	{
		setCursor(Qt::PointingHandCursor);
		QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		policy.setHeightForWidth(true);
		setSizePolicy(policy);
		if (QWidget *window = mainWindow())
			window->installEventFilter(this);
		sync();
	}

	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override
	{
		return QFontMetrics(uiFont(13, 600))
			       .boundingRect(QRect(0, 0, qMax(60, width - 24), 1000), Qt::TextWordWrap, text_)
			       .height() +
		       16;
	}
	QSize sizeHint() const override { return {200, heightForWidth(qMax(200, width()))}; }

protected:
	bool eventFilter(QObject *object, QEvent *event) override
	{
		if (event->type() == QEvent::DynamicPropertyChange &&
		    static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == kProperty)
			sync();
		return QWidget::eventFilter(object, event);
	}
	void mousePressEvent(QMouseEvent *) override { setAlarm(QString()); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), color::live);
		p.setFont(uiFont(13, 600));
		p.setPen(color::onLive);
		p.drawText(rect().adjusted(12, 8, -12, -8), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, text_);
	}

private:
	void sync()
	{
		text_ = currentAlarm();
		setAccessibleName(text_);
		setVisible(!text_.isEmpty());
		updateGeometry();
		update();
	}
	QString text_;
};

} // namespace

void setAlarm(const QString &text)
{
	if (QWidget *window = mainWindow())
		window->setProperty(kProperty, text);
}

QString currentAlarm()
{
	QWidget *window = mainWindow();
	return window ? window->property(kProperty).toString() : QString();
}

QWidget *alarmStrip(QWidget *parent)
{
	return new AlarmStrip(parent);
}

} // namespace laycue::ui
