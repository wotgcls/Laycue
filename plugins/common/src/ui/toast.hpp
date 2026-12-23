// A short message that floats over the bottom of a panel, above the big buttons, so nothing moves under the mouse.
#pragma once

#include <QLabel>

#include <algorithm>

namespace laycue::ui {

inline void floatToast(QLabel *toast, const QString &text, int above = 76)
{
	QWidget *host = toast->parentWidget();
	if (!host)
		return;
	const int width = std::max(120, host->width() - 16);
	toast->setText(text);
	toast->setWordWrap(true);
	toast->setAlignment(Qt::AlignCenter);
	toast->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	const int height = std::max(toast->heightForWidth(width), toast->sizeHint().height());
	toast->setGeometry(8, std::max(0, host->height() - height - above), width, height);
	toast->show();
	toast->raise();
}

} // namespace laycue::ui
