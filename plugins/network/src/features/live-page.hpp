// Asks YouTube's public page of the operator's channel, about once a minute while OBS streams, whether the broadcast
// is really on air. Off until the operator types their channel in. UI thread only; nothing blocks.
#pragma once

#include "core/guard.hpp"
#include "net/http.hpp"

#include <QObject>
#include <QPointer>

#include <functional>

namespace laycue::network {

class LivePage : public QObject {
public:
	using Handler = std::function<void(LiveState)>;
	explicit LivePage(QObject *parent = nullptr);
	~LivePage() override;

	void ask(const QString &channel, Handler handler);
	void cancel();

private:
	void fetch(const QUrl &url, int redirectsLeft);
	void finish(LiveState state);

	laycue::net::Http http_;
	QPointer<laycue::net::Reply> reply_;
	Handler handler_;
	QByteArray body_;
};

} // namespace laycue::network
