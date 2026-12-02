// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCommandLineParser>
#include <QDir>
#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

#include "appinfo.h"
#include "apppaths.h"
#include "coverimageprovider.h"
#include "devices.h"
#include "desktop.h"
#include "discord.h"
#include "labelpreviewprovider.h"
#include "labels.h"
#include "listenbrainz.h"
#include "library.h"
#include "minidisc.h"
#include "ondevice.h"
#include "playback.h"
#include "sendtodevice.h"
#include "spinecolors.h"
#include "sync.h"

int main(int argc, char *argv[])
{
    // QApplication (not QGuiApplication): Plasma's platform theme only offers its native file
    // dialog (multi-select, Ctrl+A, type-to-find) to widget applications; Qt Quick's own
    // fallback dialog can't select several files.
    QApplication app(argc, argv);
    QGuiApplication::setApplicationName(mmm::AppInfo::name());
    QGuiApplication::setApplicationDisplayName(mmm::AppInfo::displayName());
    QGuiApplication::setOrganizationName(mmm::AppInfo::organization());
    QGuiApplication::setApplicationVersion(mmm::AppInfo::version());
    QGuiApplication::setDesktopFileName(mmm::AppInfo::name());

    QIcon appIcon;
    for (const int sz : {16, 32, 48, 64, 128, 256})
        appIcon.addFile(QStringLiteral(":/mmm/icons/music-md-manager-%1.png").arg(sz), QSize(sz, sz));
    QApplication::setWindowIcon(appIcon);

    QCommandLineParser parser;
    parser.setApplicationDescription(mmm::AppInfo::displayName());
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption quitAfterLoad(
        QStringLiteral("quit-after-load"),
        QStringLiteral("Load the UI, then exit immediately (smoke test)."));
    const QCommandLineOption databaseOpt(
        QStringLiteral("database"),
        QStringLiteral("Library database to use (default: %1).").arg(mmm::AppPaths::defaultDatabasePath()),
        QStringLiteral("FILE"), mmm::AppPaths::defaultDatabasePath());
    const QCommandLineOption noScanOpt(
        QStringLiteral("no-scan"), QStringLiteral("Don't scan or watch the library folders."));
    const QCommandLineOption noMprisOpt(
        QStringLiteral("no-mpris"), QStringLiteral("Don't register on D-Bus (no media keys / desktop controls)."));
    const QCommandLineOption noDevicesOpt(
        QStringLiteral("no-devices"), QStringLiteral("Don't look for USB drives / DAPs (no UDisks2)."));
    QCommandLineOption screenshotOpt(
        QStringLiteral("screenshot"), QStringLiteral("Save a PNG of the window after loading, then exit."),
        QStringLiteral("FILE"));
    screenshotOpt.setFlags(QCommandLineOption::HiddenFromHelp); // development / testing aid
    QCommandLineOption screenshotDelayOpt(
        QStringLiteral("screenshot-delay"), QStringLiteral("Milliseconds to wait before --screenshot."),
        QStringLiteral("MS"), QStringLiteral("1500"));
    screenshotDelayOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOptions({quitAfterLoad, databaseOpt, noScanOpt, noMprisOpt, noDevicesOpt, screenshotOpt, screenshotDelayOpt});
    parser.process(app);

    // Fusion looks the same everywhere; its colours come from Theme (Main.qml's palette).
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("Fusion"));

    const bool scan = !parser.isSet(noScanOpt);
    const QString databasePath = parser.value(databaseOpt);
    QDir().mkpath(QFileInfo(databasePath).absolutePath());

    // Created before (and so destroyed after) the QML engine that uses it.
    Library library({.databasePath = databasePath, .scanOnStart = scan, .watch = scan});
    Playback playback({.player = {}, .mpris = !parser.isSet(noMprisOpt), .persistSettings = true});
    ListenBrainz::Options listenBrainzOptions; // after Playback (it follows its plays)
    // Its own file next to the library's: a long scan writing the library never holds it up.
    listenBrainzOptions.databasePath = QFileInfo(databasePath).dir().filePath(QStringLiteral("scrobbles.db"));
    ListenBrainz listenBrainz(listenBrainzOptions);
    Discord discord(Discord::Options{}); // after Playback too
    Desktop desktop(Desktop::Options{{}, &Desktop::fileManagerShowItems}); // files shown selected
    Devices devices({.databasePath = databasePath, .monitor = !parser.isSet(noDevicesOpt)});
    Sync sync({.databasePath = databasePath, .cacheDir = {}});
    OnDevice onDevice({.databasePath = databasePath});
    MiniDisc miniDisc({.backend = {}, .monitor = !parser.isSet(noDevicesOpt)});
    SendToDevice sendToDevice(nullptr);
    SpineColors spineColors(mmm::AppPaths::coverCacheDir(), nullptr); // V1: the MD pile's case colours
    Labels labels({.databasePath = databasePath,
                   .workDir = {},
                   .printerPrograms = {},
                   .persistSettings = true,
                   .discoverPrintersOnStart = !parser.isSet(quitAfterLoad)});
    QObject::connect(&playback, &Playback::quitRequested, &app, &QCoreApplication::quit);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("cover"), new CoverImageProvider(mmm::AppPaths::coverCacheDir()));
    engine.addImageProvider(QStringLiteral("coverround"), // Q4: the transport bar's disc
                            new CoverImageProvider(mmm::AppPaths::coverCacheDir(), CoverImageProvider::Shape::Round));
    engine.addImageProvider(QStringLiteral("labelpreview"), new LabelPreviewProvider(labels.previewStore()));
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(EXIT_FAILURE); }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("MusicMdManager"), QStringLiteral("Main"));

    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        QObject::connect(&playback, &Playback::raiseRequested, window, [window] {
            if (!QMetaObject::invokeMethod(window, "raiseApp")) {
                window->show();
                window->raise();
                window->requestActivate();
            }
        });
    }

    if (parser.isSet(quitAfterLoad))
        QTimer::singleShot(0, &app, &QCoreApplication::quit);

    if (parser.isSet(screenshotOpt)) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        const QString file = parser.value(screenshotOpt);
        QTimer::singleShot(parser.value(screenshotDelayOpt).toInt(), &app, [window, file] {
            const bool ok = window && window->grabWindow().save(file);
            QCoreApplication::exit(ok ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }

    return QGuiApplication::exec();
}
