#include "store/deck-import.hpp"

#include "store/deck-io.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace laycue::present {

namespace {

// PowerPoint draws every slide that is not hidden, as a picture 1920 wide. The paths come from the environment, so a
// file's name can never be read as part of the script. PowerPoint is only closed if nothing else was open in it.
constexpr const char *kPowerPointScript = R"($ErrorActionPreference = 'Stop'
$app = New-Object -ComObject PowerPoint.Application
$deck = $null
try {
  $deck = $app.Presentations.Open($env:LAYCUE_DECK, -1, 0, 0)
  $w = 1920
  $h = [int][Math]::Round($w * $deck.PageSetup.SlideHeight / $deck.PageSetup.SlideWidth)
  $n = 0
  foreach ($slide in $deck.Slides) {
    if ($slide.SlideShowTransition.Hidden -ne 0) { continue }
    $n++
    $slide.Export((Join-Path $env:LAYCUE_OUT ('{0:d3}.png' -f $n)), 'PNG', $w, $h)
  }
} finally {
  if ($deck) { $deck.Close() }
  if ($app.Presentations.Count -eq 0) { $app.Quit() }
}
)";

// LibreOffice does the same through a small macro, kept in a profile of its own that is thrown away afterwards. DECK and
// FOLDER are filled in as file:// addresses.
constexpr const char *kLibreOfficeMacro = R"(Function Prop(n, v)
  Dim p As New com.sun.star.beans.PropertyValue
  p.Name = n
  p.Value = v
  Prop = p
End Function

Sub Slides
  On Error Goto Done
  Dim doc, page, filter, i, n, h
  doc = StarDesktop.loadComponentFromURL("DECK", "_blank", 0, Array(Prop("Hidden", True), Prop("ReadOnly", True), Prop("MacroExecutionMode", 0)))
  filter = createUnoService("com.sun.star.drawing.GraphicExportFilter")
  n = 0
  For i = 0 To doc.DrawPages.Count - 1
    page = doc.DrawPages.getByIndex(i)
    If page.Visible Then
      n = n + 1
      h = CLng(1920 * page.Height / page.Width)
      filter.setSourceDocument(page)
      filter.filter(Array(Prop("URL", "FOLDER/" & Format(n, "000") & ".png"), Prop("MediaType", "image/png"), Prop("FilterData", Array(Prop("PixelWidth", 1920), Prop("PixelHeight", h)))))
    End If
  Next i
  doc.close(True)
Done:
  StarDesktop.terminate()
End Sub
)";

QString findLibreOffice()
{
	QStringList places;
#ifdef _WIN32
	for (const char *root : {"ProgramFiles", "ProgramW6432", "ProgramFiles(x86)"}) {
		const QString folder = qEnvironmentVariable(root);
		if (!folder.isEmpty())
			places << folder + QStringLiteral("/LibreOffice/program/soffice.exe");
	}
#elif defined(__APPLE__)
	places << QStringLiteral("/Applications/LibreOffice.app/Contents/MacOS/soffice");
#else
	places << QStandardPaths::findExecutable(QStringLiteral("soffice"))
	       << QStandardPaths::findExecutable(QStringLiteral("libreoffice"));
#endif
	for (const QString &p : places) {
		if (!p.isEmpty() && QFileInfo(p).isExecutable())
			return p;
	}
	return QString();
}

} // namespace

DeckImport::DeckImport(QObject *parent) : QObject(parent)
{
	limit_.setSingleShot(true);
	connect(&limit_, &QTimer::timeout, this, [this]() { process_.kill(); });
	watch_.setInterval(400);
	connect(&watch_, &QTimer::timeout, this, &DeckImport::countPictures);
	connect(&process_, &QProcess::finished, this, &DeckImport::finished);
	connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart)
			finished(-1, QProcess::CrashExit);
	});
#ifdef _WIN32
	process_.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a) {
		a->flags |= 0x08000000; // CREATE_NO_WINDOW: no black window flashes up during a service
	});
#endif
	process_.setStandardOutputFile(QProcess::nullDevice());
}

DeckImport::~DeckImport()
{
	cancel();
}

void DeckImport::cancel()
{
	busy_ = false;
	route_ = Route::None;
	limit_.stop();
	watch_.stop();
	if (process_.state() != QProcess::NotRunning) {
		process_.kill();
		process_.waitForFinished(1000);
	}
}

void DeckImport::fail(const char *key)
{
	busy_ = false;
	route_ = Route::None;
	limit_.stop();
	watch_.stop();
	work_.reset();
	emit failed(QString::fromLatin1(key));
}

void DeckImport::open(const QStringList &files)
{
	if (busy_ || files.isEmpty())
		return;
	QString presentation;
	QStringList pictures;
	for (const QString &f : files) {
		const FileKind kind = kindOf(f.toStdString());
		if (kind == FileKind::Presentation && presentation.isEmpty())
			presentation = f;
		else if (kind == FileKind::Picture)
			pictures << f;
	}
	if (presentation.isEmpty() && pictures.isEmpty()) {
		emit failed(QStringLiteral("Laycue.Present.NotSlides"));
		return;
	}
	busy_ = true;
	work_ = std::make_unique<QTemporaryDir>();
	if (!work_->isValid() || !QDir(work_->path()).mkpath(QStringLiteral("out"))) {
		fail("Laycue.Present.NoRoom");
		return;
	}
	if (presentation.isEmpty()) {
		openPictures(pictures);
		return;
	}
	title_ = QFileInfo(presentation).completeBaseName();
	// A copy with a plain name: the original stays untouched and may stay open in PowerPoint.
	const QString copy = work_->filePath(QStringLiteral("deck.") + QFileInfo(presentation).suffix().toLower());
	QFile in(presentation);
	if (!QFile::copy(presentation, copy) || !in.open(QIODevice::ReadOnly)) {
		fail("Laycue.Present.CantRead");
		return;
	}
	const QByteArray bytes = in.readAll();
	total_ = slidesInPptx({bytes.begin(), bytes.end()});
	office_ = copy;
	emit progress(0, total_);
#ifdef _WIN32
	startPowerPoint();
#else
	startLibreOffice();
#endif
}

void DeckImport::openPictures(QStringList files)
{
	std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) {
		return naturalLess(QFileInfo(a).fileName().toStdString(), QFileInfo(b).fileName().toStdString());
	});
	title_ = files.size() == 1 ? QFileInfo(files.front()).completeBaseName()
				   : QFileInfo(files.front()).absoluteDir().dirName();
	int n = 0;
	for (const QString &f : files) {
		QImageReader reader(f);
		reader.setAutoTransform(true);
		const QSize size = reader.size();
		if (size.width() > 3840 || size.height() > 2160)
			reader.setScaledSize(size.scaled(3840, 2160, Qt::KeepAspectRatio));
		const QImage image = reader.read();
		if (image.isNull())
			continue;
		if (image.save(work_->filePath(QStringLiteral("out/%1.png").arg(++n, 3, 10, QLatin1Char('0')))))
			emit progress(n, int(files.size()));
	}
	gather();
}

void DeckImport::runProgram(const QString &program, const QStringList &arguments, int seconds)
{
	limit_.start(seconds * 1000);
	process_.setWorkingDirectory(work_->path());
	process_.start(program, arguments);
}

void DeckImport::startPowerPoint()
{
	route_ = Route::PowerPoint;
	const QString shell = qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows")) +
			      QStringLiteral("/System32/WindowsPowerShell/v1.0/powershell.exe");
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	environment.insert(QStringLiteral("LAYCUE_DECK"), QDir::toNativeSeparators(office_));
	environment.insert(QStringLiteral("LAYCUE_OUT"),
			   QDir::toNativeSeparators(work_->filePath(QStringLiteral("out"))));
	process_.setProcessEnvironment(environment);
	const QString script = QString::fromLatin1(kPowerPointScript);
	const QByteArray utf16(reinterpret_cast<const char *>(script.utf16()), script.size() * 2);
	watch_.start();
	runProgram(shell,
		   {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-EncodedCommand"),
		    QString::fromLatin1(utf16.toBase64())},
		   300);
}

void DeckImport::startLibreOffice()
{
	program_ = findLibreOffice();
	if (program_.isEmpty()) {
		fail("Laycue.Present.NeedsOffice");
		return;
	}
	// The first start only makes the profile (LibreOffice writes its own empty macros into a new one).
	route_ = Route::LibreOfficeProfile;
	runProgram(program_, libreOfficeArguments() << QStringLiteral("--terminate_after_init"), 90);
}

// A profile of its own, so a LibreOffice window that is already open is left alone.
QStringList DeckImport::libreOfficeArguments() const
{
	return {QStringLiteral("--headless"), QStringLiteral("--norestore"),
		QStringLiteral("-env:UserInstallation=") +
			QUrl::fromLocalFile(work_->filePath(QStringLiteral("profile"))).toString(QUrl::FullyEncoded)};
}

void DeckImport::runMacro()
{
	const auto address = [this](const QString &name) {
		return QUrl::fromLocalFile(work_->filePath(name)).toString(QUrl::FullyEncoded);
	};
	QString macro = QString::fromLatin1(kLibreOfficeMacro);
	macro.replace(QStringLiteral("\"DECK\""),
		      QLatin1Char('"') + address(QFileInfo(office_).fileName()) + QLatin1Char('"'));
	macro.replace(QStringLiteral("\"FOLDER/"),
		      QLatin1Char('"') + address(QStringLiteral("out")) + QLatin1Char('/'));
	QDir profile(work_->filePath(QStringLiteral("profile/user/basic/Standard")));
	profile.mkpath(QStringLiteral("."));
	QFile file(profile.filePath(QStringLiteral("Module1.xba")));
	const QString module =
		QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
			       "<!DOCTYPE script:module PUBLIC \"-//OpenOffice.org//DTD OfficeDocument 1.0//EN\" "
			       "\"module.dtd\">\n"
			       "<script:module xmlns:script=\"http://openoffice.org/2000/script\" "
			       "script:name=\"Module1\" script:language=\"StarBasic\">%1</script:module>\n")
			.arg(macro.toHtmlEscaped());
	if (!file.open(QIODevice::WriteOnly) || file.write(module.toUtf8()) <= 0) {
		fail("Laycue.Present.NoRoom");
		return;
	}
	file.close();
	route_ = Route::LibreOffice;
	watch_.start();
	runProgram(program_, libreOfficeArguments() << QStringLiteral("macro:///Standard.Module1.Slides"), 300);
}

void DeckImport::countPictures()
{
	emit progress(int(made().size()), total_);
}

QStringList DeckImport::made() const
{
	return work_ ? QDir(work_->filePath(QStringLiteral("out")))
			       .entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name)
		     : QStringList();
}

void DeckImport::finished(int exitCode, QProcess::ExitStatus status)
{
	if (!busy_)
		return;
	limit_.stop();
	watch_.stop();
	const bool well = exitCode == 0 && status == QProcess::NormalExit;
	if (route_ == Route::PowerPoint) {
		if (well && !made().isEmpty()) {
			gather();
			return;
		}
		// No PowerPoint here, or it could not open the file: start again the other way.
		obs_log(LOG_INFO, "Slides: PowerPoint did not make the slides (%d): %s", exitCode,
			process_.readAllStandardError().left(300).constData());
		QDir out(work_->filePath(QStringLiteral("out")));
		for (const QString &f : made())
			out.remove(f);
		startLibreOffice();
		return;
	}
	if (route_ == Route::LibreOfficeProfile) {
		runMacro();
		return;
	}
	gather(); // says so itself when nothing was made
}

void DeckImport::gather()
{
	const QStringList pictures = made();
	if (pictures.isEmpty()) {
		fail("Laycue.Present.CantOpen");
		return;
	}
	QDir decks(decksFolder());
	decks.mkpath(QStringLiteral("."));
	std::vector<std::string> taken;
	for (const QString &name : decks.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
		taken.push_back(name.toStdString());
	Deck deck;
	deck.title = title_.toStdString();
	deck.id = deckId(deck.title, taken);
	const QString folder = decks.filePath(QString::fromStdString(deck.id));
	bool well = decks.mkpath(folder);
	for (const QString &name : pictures) {
		const QString to = folder + QLatin1Char('/') + name;
		well = well && QFile::copy(work_->filePath(QStringLiteral("out/") + name), to);
		deck.slides.push_back(to.toStdString());
	}
	if (!well || !saveDeck(deck, folder)) {
		deleteDeck(deck.id);
		fail("Laycue.Present.NoRoom");
		return;
	}
	busy_ = false;
	route_ = Route::None;
	work_.reset();
	emit ready(deck);
}

} // namespace laycue::present
