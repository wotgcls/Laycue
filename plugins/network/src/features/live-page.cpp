#include "features/live-page.hpp"

#include <obs-module.h>
#include <plugin-support.h>

namespace laycue::network {

namespace {
constexpr int kTimeoutMs = 15000;
constexpr int kMaxBytes = 4 * 1024 * 1024;

bool isYouTube(const QUrl &url)
{
	return url.scheme() == QLatin1String("https") && url.host() == QLatin1String("www.youtube.com");
}
} // namespace

LivePage::LivePage(QObject *parent) : QObject(parent) {}

LivePage::~LivePage()
{
	cancel();
}

void LivePage::cancel()
{
	handler_ = nullptr;
	if (!reply_)
		return;
	reply_->disconnect(this);
	reply_->abort();
	reply_->deleteLater();
	reply_ = nullptr;
}

void LivePage::ask(const QString &channel, Handler handler)
{
	cancel();
	const std::string address = livePageAddress(channel.toStdString());
	if (address.empty() || !laycue::net::Http::secureAvailable()) {
		if (handler)
			handler(LiveState::Unknown);
		return;
	}
	handler_ = std::move(handler);
	fetch(QUrl(QString::fromStdString(address)), 2);
}

void LivePage::fetch(const QUrl &url, int redirectsLeft)
{
	body_.clear();
	laycue::net::Reply *reply = http_.get(
		url, {{"User-Agent", "Mozilla/5.0 (compatible; Laycue)"}, {"Accept-Language", "en-US"}}, kTimeoutMs);
	if (!reply) {
		finish(LiveState::Unknown);
		return;
	}
	reply_ = reply;
	connect(reply, &laycue::net::Reply::readyRead, this, [this, reply]() {
		body_ += reply->readAll();
		if (body_.size() > kMaxBytes)
			body_.truncate(kMaxBytes);
	});
	connect(reply, &laycue::net::Reply::finished, this, [this, reply, redirectsLeft]() {
		try {
			body_ += reply->readAll();
			const int status = reply->status();
			const bool failed = reply->failed();
			const QUrl next = reply->url().resolved(reply->location());
			reply_ = nullptr;
			reply->deleteLater();
			if (!failed && status >= 300 && status < 400 && redirectsLeft > 0 && isYouTube(next)) {
				fetch(next, redirectsLeft - 1);
				return;
			}
			finish(!failed && status == 200 ? readLivePage(body_.toStdString()) : LiveState::Unknown);
		} catch (...) {
			obs_log(LOG_ERROR, "Laycue Network: could not read the live page");
		}
	});
}

void LivePage::finish(LiveState state)
{
	body_.clear();
	const Handler handler = std::move(handler_);
	handler_ = nullptr;
	if (handler)
		handler(state);
}

} // namespace laycue::network
