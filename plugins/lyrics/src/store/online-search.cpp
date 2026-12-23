#include "store/online-search.hpp"

#include "net/http.hpp"

#include <plugin-support.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <memory>

namespace laycue::lyrics {

namespace {

constexpr int kTimeoutMs = 15000;

std::vector<OnlineSong> parseLrclib(const QByteArray &json)
{
	std::vector<OnlineSong> out;
	const QJsonDocument doc = QJsonDocument::fromJson(json);
	if (!doc.isArray())
		return out;
	for (const QJsonValue value : doc.array()) {
		const QJsonObject o = value.toObject();
		OnlineSong s;
		s.source = OnlineSource::Lrclib;
		s.id = o.value(QStringLiteral("id")).toVariant().toLongLong();
		s.title = o.value(QStringLiteral("trackName")).toString().toStdString();
		if (s.title.empty())
			s.title = o.value(QStringLiteral("name")).toString().toStdString();
		s.artist = o.value(QStringLiteral("artistName")).toString().toStdString();
		s.album = o.value(QStringLiteral("albumName")).toString().toStdString();
		s.durationSeconds = int(o.value(QStringLiteral("duration")).toDouble());
		s.instrumental = o.value(QStringLiteral("instrumental")).toBool();
		s.plainLyrics = o.value(QStringLiteral("plainLyrics")).toString().toStdString();
		s.syncedLyrics = o.value(QStringLiteral("syncedLyrics")).toString().toStdString();
		out.push_back(s);
	}
	return out;
}

// lyrics.ovh lists songs (from Deezer) without words: {"data":[{"title":..,"artist":{"name":..}}]}.
std::vector<OnlineSong> parseOvhSuggest(const QByteArray &json)
{
	std::vector<OnlineSong> out;
	const QJsonArray data = QJsonDocument::fromJson(json).object().value(QStringLiteral("data")).toArray();
	for (const QJsonValue value : data) {
		const QJsonObject o = value.toObject();
		OnlineSong s;
		s.source = OnlineSource::LyricsOvh;
		s.needsWords = true;
		s.id = o.value(QStringLiteral("id")).toVariant().toLongLong();
		s.title = o.value(QStringLiteral("title")).toString().toStdString();
		s.artist = o.value(QStringLiteral("artist"))
				   .toObject()
				   .value(QStringLiteral("name"))
				   .toString()
				   .toStdString();
		s.album = o.value(QStringLiteral("album"))
				  .toObject()
				  .value(QStringLiteral("title"))
				  .toString()
				  .toStdString();
		s.durationSeconds = o.value(QStringLiteral("duration")).toInt();
		if (!s.title.empty() && !s.artist.empty())
			out.push_back(s);
	}
	return out;
}

} // namespace

OnlineSearch::OnlineSearch(QObject *parent) : QObject(parent), http_(new net::Http(this)) {}

void OnlineSearch::get(const QUrl &url, QPointer<net::Reply> &slot,
		       std::function<void(bool, const QByteArray &, const QString &)> done)
{
	if (slot) {
		slot->abort();
		slot->deleteLater();
	}
	const net::Reply::Headers headers = {
		{"User-Agent", QByteArray("Laycue Lyrics ") + PLUGIN_VERSION + " (https://github.com/wotgcls/Laycue)"},
		{"Accept", "application/json"},
	};
	net::Reply *reply = http_->get(url, headers, kTimeoutMs);
	slot = reply;
	auto body = std::make_shared<QByteArray>();
	connect(reply, &net::Reply::readyRead, this, [reply, body]() { body->append(reply->readAll()); });
	QPointer<net::Reply> *slotPtr = &slot;
	connect(reply, &net::Reply::finished, this, [this, reply, body, slotPtr, done]() {
		reply->deleteLater();
		if (*slotPtr != reply)
			return; // a newer request took over
		slotPtr->clear();
		body->append(reply->readAll());
		const bool ok = reply->ok() && reply->status() == 200;
		const QString error = reply->failed() ? reply->errorString()
						      : QStringLiteral("HTTP %1").arg(reply->status());
		done(ok, *body, error);
	});
}

void OnlineSearch::search(const QString &query)
{
	query_ = query;
	if (!net::Http::secureAvailable()) {
		emit failed(query, QStringLiteral("secure"));
		return;
	}
	const std::string typed = query.toStdString();
	std::vector<std::string> urls = searchUrls(typed);
	if (urls.size() >= kMostAtOnce)
		urls.resize(kMostAtOnce - 1);
	urls.push_back(ovhSuggestUrl(typed)); // it lists more songs; their words come when one is picked
	askAll(urls, [this, query, typed](const std::vector<OnlineSong> &songs, bool answered, const QString &error) {
		if (!songs.empty()) {
			emit found(query, mergeResults(typed, songs));
			return;
		}
		if (!answered) {
			emit failed(query, error);
			return;
		}
		// Nothing at all: a word may be spelled wrong or one too many. Shorter forms, closest first.
		std::vector<std::string> looser;
		for (const std::string &q : looserQueries(typed)) {
			looser.push_back(onlineSearchUrl(q));
			looser.push_back(ovhSuggestUrl(q));
		}
		if (looser.empty()) {
			emit found(query, {});
			return;
		}
		if (looser.size() > kMostAtOnce)
			looser.resize(kMostAtOnce);
		askAll(looser, [this, query, typed](const std::vector<OnlineSong> &more, bool, const QString &) {
			emit found(query, mergeResults(typed, more));
		});
	});
}

void OnlineSearch::askAll(const std::vector<std::string> &urls,
			  std::function<void(const std::vector<OnlineSong> &, bool, const QString &)> done)
{
	struct Round {
		size_t waiting = 0;
		bool answered = false;
		QString error;
		std::vector<std::vector<OnlineSong>> songs;
	};
	auto round = std::make_shared<Round>();
	round->waiting = std::min(urls.size(), kMostAtOnce);
	round->songs.resize(round->waiting);
	for (QPointer<net::Reply> &slot : searchReplies_) { // a new search replaces one still running
		if (slot) {
			slot->abort();
			slot->deleteLater();
			slot.clear();
		}
	}
	for (size_t i = 0; i < round->songs.size(); ++i) {
		const bool ovh = urls[i].find("lyrics.ovh") != std::string::npos;
		get(QUrl(QString::fromStdString(urls[i])), searchReplies_[i],
		    [round, i, ovh, done](bool ok, const QByteArray &body, const QString &error) {
			    if (ok) {
				    round->answered = true;
				    round->songs[i] = ovh ? parseOvhSuggest(body) : parseLrclib(body);
			    } else if (round->error.isEmpty()) {
				    round->error = error;
			    }
			    if (--round->waiting > 0)
				    return;
			    std::vector<OnlineSong> all;
			    for (const std::vector<OnlineSong> &songs : round->songs)
				    all.insert(all.end(), songs.begin(), songs.end());
			    done(all, round->answered, round->error);
		    });
	}
}

void OnlineSearch::fetchWords(const OnlineSong &song)
{
	// The bigger song book is asked first, with the title as listed then tidied and the whole "singer song"
	// line as well as the title alone; the smaller site follows with both spellings. One succeeds to words.
	const std::string clean = cleanSongTitle(song.title);
	std::vector<WordsTry> tries;
	const auto add = [&](bool ovh, const std::string &artist, const std::string &text) {
		for (const WordsTry &t : tries) {
			if (t.ovh == ovh && t.artist == artist && t.text == text)
				return;
		}
		tries.push_back({ovh, artist, text});
	};
	add(false, std::string(), song.artist + " " + song.title);
	add(false, std::string(), song.artist + " " + clean);
	add(false, std::string(), clean);
	add(false, std::string(), song.title);
	add(true, song.artist, song.title);
	add(true, song.artist, clean);
	tryWords(song, tries, 0, QStringLiteral("no words"));
}

void OnlineSearch::tryWords(const OnlineSong &song, std::vector<WordsTry> tries, size_t index, const QString &reason)
{
	if (index >= tries.size()) {
		emit wordsFailed(song, reason);
		return;
	}
	const WordsTry attempt = tries[index];
	const QUrl url(QString::fromStdString(attempt.ovh ? ovhLyricsUrl(attempt.artist, attempt.text)
							  : onlineSearchUrl(attempt.text)));
	get(url, wordsReply_,
	    [this, song, tries, index, attempt](bool ok, const QByteArray &body, const QString &error) {
		    if (ok && attempt.ovh) {
			    const QString words =
				    QJsonDocument::fromJson(body).object().value(QStringLiteral("lyrics")).toString();
			    if (!words.trimmed().isEmpty()) {
				    OnlineSong withWords = song;
				    withWords.needsWords = false;
				    withWords.plainLyrics = cleanOvhLyrics(words.toStdString());
				    emit wordsReady(withWords);
				    return;
			    }
		    } else if (ok) {
			    for (const OnlineSong &candidate : parseLrclib(body)) {
				    // A search can answer with another song: only the same title will do.
				    if (!sameTitle(candidate.title, song.title) ||
					songFromOnline(candidate).sections.empty())
					    continue;
				    OnlineSong withWords = candidate;
				    withWords.title = song.title;
				    withWords.artist = song.artist;
				    withWords.needsWords = false;
				    emit wordsReady(withWords);
				    return;
			    }
		    }
		    tryWords(song, tries, index + 1, ok ? QStringLiteral("no words") : error);
	    });
}

} // namespace laycue::lyrics
