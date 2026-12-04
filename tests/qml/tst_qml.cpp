// SPDX-License-Identifier: GPL-3.0-or-later
#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QtQuickTest/quicktest.h>

#include "coverimageprovider.h"
#include "devices.h"
#include "fakenetmd.h"
#include "labelpreviewprovider.h"
#include "labels.h"
#include "minidisc.h"
#include "sendtodevice.h"
#include "spinecolors.h"
#include "ondevice.h"
#include "sync.h"
#include "fixturelibrary.h"
#include "desktop.h"
#include "discord.h"
#include "fakediscord.h"
#include "library.h"
#include "listenbrainz.h"
#include "playback.h"
#include "secretstore.h"
#include "testhttpserver.h"

// Gives the QML tests a real (fixture) Library and the cover image provider.
// QML can save screenshots of views to $MMM_SCREENSHOT_DIR (context property `screenshotDir`).
// `fakeRecorder` in the tests: puts the shared in-memory recorder back (after wiping it, say).
class FakeRecorderControl : public QObject
{
    Q_OBJECT

public:
    explicit FakeRecorderControl(std::shared_ptr<mmm::test::FakeRecorder> recorder) : m_recorder(std::move(recorder)) {}
    Q_INVOKABLE void reset() { m_recorder->reset(); }
    Q_INVOKABLE void setHeader(const QString &raw)
    {
        std::lock_guard lock(m_recorder->mutex);
        m_recorder->header = raw;
    }

private:
    std::shared_ptr<mmm::test::FakeRecorder> m_recorder;
};

// The web pages the app asked the browser to open (none really opens): `openedUrls.all()`.
class OpenedUrls : public QObject
{
    Q_OBJECT

public:
    Q_INVOKABLE QStringList all() const { return urls; }
    QStringList urls;
};

// The stand-in Discord (M15) as QML sees it: `fakeDiscord.activities()` (SET_ACTIVITY args, oldest
// first), `.connections()`, `.clear()`.
class FakeDiscordControl : public QObject
{
    Q_OBJECT

public:
    explicit FakeDiscordControl(mmm::test::FakeDiscord *discord) : m_discord(discord) {}
    Q_INVOKABLE QVariantList activities() const
    {
        QVariantList out;
        for (const QJsonObject &a : m_discord->activities())
            out << a.toVariantMap();
        return out;
    }
    Q_INVOKABLE int connections() const { return m_discord->connections(); }
    Q_INVOKABLE void clear() { m_discord->clear(); }

private:
    mmm::test::FakeDiscord *m_discord;
};

// The fake CUPS `lp` invocations recorded during QML tests (never touches a real printer).
class FakeLabelPrinterControl : public QObject
{
    Q_OBJECT

public:
    explicit FakeLabelPrinterControl(QString logPath) : m_logPath(std::move(logPath)) {}
    Q_INVOKABLE QString logText() const
    {
        QFile f(m_logPath);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }
    Q_INVOKABLE void clear() { QFile::remove(m_logPath); }

private:
    QString m_logPath;
};

// Controllable in-memory secret stores for ListenBrainz QML tests (never touches real keyring/pass).
class FakeSecretStores : public QObject
{
    Q_OBJECT

public:
    FakeSecretStores()
    {
        keyring->pretendBackend = mmm::SecretBackend::Keyring;
        pass->pretendBackend = mmm::SecretBackend::Pass;
        memory->pretendBackend = mmm::SecretBackend::Memory;
    }

    mmm::SecretStoreProbe probe()
    {
        mmm::SecretStoreProbe p;
        p.keyringAvailable = [this] { return m_keyringAvailable; };
        p.passAvailable = [this] { return m_passAvailable; };
        p.makeKeyring = [this] { return keyring; };
        p.makePass = [this] { return pass; };
        p.makeMemory = [this] { return memory; };
        return p;
    }

    Q_INVOKABLE void reset()
    {
        m_keyringAvailable = true;
        m_passAvailable = true;
        keyring->values.clear();
        keyring->failWith.clear();
        keyring->failureIsUnusable = true;
        pass->values.clear();
        pass->failWith.clear();
        pass->failureIsUnusable = true;
        memory->values.clear();
        memory->failWith.clear();
        if (ListenBrainz::instance()) {
            ListenBrainz::instance()->setSecretBackend(QStringLiteral("auto"));
            ListenBrainz::instance()->refreshSecretStoreAvailability();
        }
    }
    Q_INVOKABLE void setAvailability(bool kr, bool ps)
    {
        m_keyringAvailable = kr;
        m_passAvailable = ps;
        if (ListenBrainz::instance())
            ListenBrainz::instance()->refreshSecretStoreAvailability();
    }
    Q_INVOKABLE void setKeyringToken(const QString &t)
    {
        if (t.isEmpty())
            keyring->values.remove(kTokenKey);
        else
            keyring->values.insert(kTokenKey, t);
    }
    Q_INVOKABLE void setPassToken(const QString &t)
    {
        if (t.isEmpty())
            pass->values.remove(kTokenKey);
        else
            pass->values.insert(kTokenKey, t);
    }
    Q_INVOKABLE QString keyringToken() const { return keyring->values.value(kTokenKey); }
    Q_INVOKABLE QString passToken() const { return pass->values.value(kTokenKey); }
    Q_INVOKABLE QString memoryToken() const { return memory->values.value(kTokenKey); }
    Q_INVOKABLE void setKeyringError(const QString &err) { keyring->failWith = err; }
    Q_INVOKABLE void setPassError(const QString &err) { pass->failWith = err; }
    Q_INVOKABLE void simulateRestore(const QString &user, bool enabled)
    {
        if (ListenBrainz::instance())
            ListenBrainz::instance()->scrobbler()->restore(user, enabled);
    }

    std::shared_ptr<mmm::MemorySecretStore> keyring = std::make_shared<mmm::MemorySecretStore>();
    std::shared_ptr<mmm::MemorySecretStore> pass = std::make_shared<mmm::MemorySecretStore>();
    std::shared_ptr<mmm::MemorySecretStore> memory = std::make_shared<mmm::MemorySecretStore>();

private:
    static inline const QString kTokenKey = QString::fromLatin1(mmm::Scrobbler::kTokenKey);
    bool m_keyringAvailable = true;
    bool m_passAvailable = true;
};

// A stand-in ListenBrainz for the dialog tests (M14): the token "GOOD" is alice's, any other is
// unknown; listens are always taken.
std::unique_ptr<mmm::test::TestHttpServer> makeFakeListenBrainz()
{
    using Server = mmm::test::TestHttpServer;
    auto server = std::make_unique<Server>();
    if (!server->listen())
        qFatal("could not start the fake ListenBrainz");
    server->route(QStringLiteral("/1/validate-token"), [](const Server::Request &r) {
        if (r.headers.value("authorization") == "Token GOOD")
            return Server::Response{200, "{\"code\":200,\"message\":\"Token valid.\",\"valid\":true,\"user_name\":\"alice\"}", {}, 0, -1};
        return Server::Response{200, "{\"code\":200,\"message\":\"Token invalid.\",\"valid\":false}", {}, 0, -1};
    });
    server->route(QStringLiteral("/1/submit-listens"), 200, "{\"status\":\"ok\"}");
    return server;
}

class Setup : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void applicationAvailable()
    {
        const QString db = mmm::test::buildFixtureLibrary(m_dir.path());
        if (db.isEmpty())
            qFatal("could not build the fixture library");
        m_library = std::make_unique<Library>(Library::Options{.databasePath = db, .scanOnStart = false, .watch = false});
        m_playback = std::make_unique<Playback>(Playback::Options{
            .player = {.audioSink = "fakesink sync=true"}, .mpris = false, .persistSettings = false});
        // ListenBrainz: a stand-in server, in-memory secret stores, no browser (the pages it would
        // open are counted in `openedUrls`).
        m_listenBrainzServer = makeFakeListenBrainz();
        ListenBrainz::Options lb;
        lb.databasePath = m_dir.filePath(QStringLiteral("scrobbles.db"));
        lb.persistSettings = false;
        lb.secretStoreProbe = m_fakeSecretStores.probe();
        lb.baseUrl = m_listenBrainzServer->url(QStringLiteral("/"));
        lb.openUrl = [this](const QUrl &url) { m_openedUrls.urls << url.toString(); };
        lb.watchNetwork = false;
        m_listenBrainz = std::make_unique<ListenBrainz>(lb);
        // Discord: a stand-in Discord app in a temp dir (application id 123456789012345678).
        QDir(m_dir.path()).mkpath(QStringLiteral("discord"));
        m_fakeDiscord = std::make_unique<mmm::test::FakeDiscord>(m_dir.filePath(QStringLiteral("discord")));
        if (!m_fakeDiscord->listen())
            qFatal("could not start the fake Discord");
        m_fakeDiscordControl = std::make_unique<FakeDiscordControl>(m_fakeDiscord.get());
        Discord::Options discord;
        discord.persistSettings = false;
        discord.ipcDirs = QStringList{m_dir.filePath(QStringLiteral("discord"))};
        discord.openUrl = [this](const QUrl &url) { m_openedUrls.urls << url.toString(); };
        discord.firstRetryMs = 100;
        discord.coalesceMs = 50;
        m_discord = std::make_unique<Discord>(discord);
        // Folders the menus would open (recorded in `openedUrls`, never opened).
        // ... and files it would show selected ("show:" + the file's URI; never the real file manager).
        m_desktop = std::make_unique<Desktop>(Desktop::Options{
            [this](const QUrl &url) { m_openedUrls.urls << url.toString(); },
            [this](const QStringList &uris, const std::function<void(bool)> &done) {
                for (const QString &u : uris)
                    m_openedUrls.urls << QStringLiteral("show:") + u;
                done(true);
            }});
        // No device detection: tests set devices with Devices.setTestDevices().
        m_devices = std::make_unique<Devices>(Devices::Options{.databasePath = db, .monitor = false});
        m_sync = std::make_unique<Sync>(Sync::Options{.databasePath = db, .cacheDir = m_dir.filePath(QStringLiteral("transcode"))});
        m_onDevice = std::make_unique<OnDevice>(OnDevice::Options{.databasePath = db});
        // NetMD: an in-memory recorder; tests add it with MiniDisc.setTestDevices().
        m_miniDisc = std::make_unique<MiniDisc>(MiniDisc::Options{mmm::test::fakeNetMd(m_recorder), false, mmm::test::fakeEncoder(),
                                                                  m_dir.filePath(QStringLiteral("md-record")), false});
        m_send = std::make_unique<SendToDevice>(nullptr);
        // The MD Visualizer's case colours (V1), from the same cover cache as the provider.
        m_spineColors = std::make_unique<SpineColors>(m_dir.filePath(QStringLiteral("covers")), nullptr);

        // MD Labels (L2): fake `lp` / `lpstat` scripts in temp dir (never touches real CUPS).
        QDir(m_dir.path()).mkpath(QStringLiteral("labels-bin"));
        const QString lpLog = m_dir.filePath(QStringLiteral("labels-bin/lp-calls.log"));
        const QString fakeLp = m_dir.filePath(QStringLiteral("labels-bin/fake-lp"));
        const QString fakeLpstat = m_dir.filePath(QStringLiteral("labels-bin/fake-lpstat"));
        auto writeScript = [](const QString &path, const QByteArray &body) {
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly))
                qFatal("could not write fake script");
            f.write(body);
            f.close();
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                             | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                             | QFileDevice::ReadOther | QFileDevice::ExeOther);
        };
        writeScript(fakeLpstat,
                    "#!/bin/sh\n"
                    "if [ \"$1\" = \"-a\" ]; then\n"
                    "  echo 'Canon_G600 accepting requests since always'\n"
                    "  echo 'Proof_Laser accepting requests since always'\n"
                    "elif [ \"$1\" = \"-d\" ]; then\n"
                    "  echo 'system default destination: Canon_G600'\n"
                    "fi\n");
        writeScript(fakeLp,
                    "#!/bin/sh\n"
                    "printf '%s\\n' \"$@\" > \"$MMM_QML_LP_LOG\"\n"
                    "echo 'request id is Canon_G600-99 (1 file(s))'\n");
        m_fakeLabelPrinter = std::make_unique<FakeLabelPrinterControl>(lpLog);
        mmm::LabelPrinterPrograms lpProgs;
        lpProgs.lp = fakeLp;
        lpProgs.lpstat = fakeLpstat;
        lpProgs.extraEnv.insert(QStringLiteral("MMM_QML_LP_LOG"), lpLog);
        m_labels = std::make_unique<Labels>(Labels::Options{
            .databasePath = db,
            .workDir = m_dir.filePath(QStringLiteral("labels-out")),
            .printerPrograms = lpProgs,
            .persistSettings = false,
            .discoverPrintersOnStart = true,
        });
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImageProvider(QStringLiteral("cover"), new CoverImageProvider(m_dir.filePath(QStringLiteral("covers"))));
        engine->addImageProvider(QStringLiteral("coverround"), new CoverImageProvider(m_dir.filePath(QStringLiteral("covers")),
                                                                                      CoverImageProvider::Shape::Round));
        engine->addImageProvider(QStringLiteral("labelpreview"), new LabelPreviewProvider(m_labels->previewStore()));
        engine->rootContext()->setContextProperty(QStringLiteral("screenshotDir"),
                                                  qEnvironmentVariable("MMM_SCREENSHOT_DIR"));
        engine->rootContext()->setContextProperty(QStringLiteral("fixtureDir"), m_dir.path());
        engine->rootContext()->setContextProperty(QStringLiteral("fakeRecorder"), &m_recorderControl);
        engine->rootContext()->setContextProperty(QStringLiteral("openedUrls"), &m_openedUrls);
        engine->rootContext()->setContextProperty(QStringLiteral("fakeSecretStores"), &m_fakeSecretStores);
        engine->rootContext()->setContextProperty(QStringLiteral("fakeDiscord"), m_fakeDiscordControl.get());
        engine->rootContext()->setContextProperty(QStringLiteral("fakeLabelPrinter"), m_fakeLabelPrinter.get());
    }

    void cleanupTestCase()
    {
        m_labels.reset();
        m_fakeLabelPrinter.reset();
        m_spineColors.reset();
        m_send.reset();
        m_miniDisc.reset();
        m_onDevice.reset();
        m_sync.reset();
        m_devices.reset();
        m_desktop.reset();
        m_discord.reset();
        m_fakeDiscordControl.reset();
        m_fakeDiscord.reset();
        m_listenBrainz.reset();
        m_listenBrainzServer.reset();
        m_playback.reset();
        m_library.reset();
    }

private:
    QTemporaryDir m_dir;
    std::unique_ptr<Library> m_library;
    std::unique_ptr<Playback> m_playback;
    std::unique_ptr<mmm::test::TestHttpServer> m_listenBrainzServer;
    FakeSecretStores m_fakeSecretStores;
    std::unique_ptr<ListenBrainz> m_listenBrainz;
    OpenedUrls m_openedUrls;
    std::unique_ptr<mmm::test::FakeDiscord> m_fakeDiscord;
    std::unique_ptr<FakeDiscordControl> m_fakeDiscordControl;
    std::unique_ptr<Discord> m_discord;
    std::unique_ptr<Desktop> m_desktop;
    std::unique_ptr<Devices> m_devices;
    std::unique_ptr<Sync> m_sync;
    std::unique_ptr<OnDevice> m_onDevice;
    std::shared_ptr<mmm::test::FakeRecorder> m_recorder = std::make_shared<mmm::test::FakeRecorder>();
    FakeRecorderControl m_recorderControl{m_recorder};
    std::unique_ptr<MiniDisc> m_miniDisc;
    std::unique_ptr<SendToDevice> m_send;
    std::unique_ptr<SpineColors> m_spineColors;
    std::unique_ptr<FakeLabelPrinterControl> m_fakeLabelPrinter;
    std::unique_ptr<Labels> m_labels;
};

QUICK_TEST_MAIN_WITH_SETUP(mmm_qml, Setup)

#include "tst_qml.moc"
