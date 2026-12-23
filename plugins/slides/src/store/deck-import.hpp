// Turns a PowerPoint file, or a handful of pictures, into a slide set. PowerPoint itself draws the slides when it is on
// this computer (Windows), so they look exactly as they were made; otherwise LibreOffice does, if it is installed.
// Everything runs beside OBS, never inside it: a slow or broken file cannot hold up the stream.
#pragma once

#include "core/deck.hpp"

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>

#include <memory>

namespace laycue::present {

class DeckImport : public QObject {
	Q_OBJECT

public:
	explicit DeckImport(QObject *parent = nullptr);
	~DeckImport() override;

	void open(const QStringList &files); // one presentation, or any number of pictures
	bool busy() const { return busy_; }
	void cancel();

signals:
	void progress(int done, int total); // total 0: not known
	void ready(const laycue::present::Deck &deck);
	void failed(const QString &localeKey);

private:
	void openPictures(QStringList files);
	void startPowerPoint();
	void startLibreOffice();
	void runMacro();
	QStringList libreOfficeArguments() const;
	void finished(int exitCode, QProcess::ExitStatus status);
	void runProgram(const QString &program, const QStringList &arguments, int seconds);
	void countPictures();
	void gather();
	void fail(const char *key);
	QStringList made() const;

	enum class Route { None, PowerPoint, LibreOfficeProfile, LibreOffice };
	Route route_ = Route::None;
	bool busy_ = false;
	QString title_;
	QString office_;
	int total_ = 0;
	QString program_;
	std::unique_ptr<QTemporaryDir> work_; // the copy being read and the pictures being made
	QProcess process_;
	QTimer limit_;
	QTimer watch_;
};

} // namespace laycue::present
