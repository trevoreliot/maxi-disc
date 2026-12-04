// SPDX-License-Identifier: GPL-3.0-or-later
#include "listenbrainz.h"

#include "playback.h"
#include "playbackcontroller.h"

#include <QDesktopServices>
#include <QJSEngine>
#include <QSettings>

namespace {
ListenBrainz *s_instance = nullptr;
}

ListenBrainz::ListenBrainz(Options options, QObject *parent)
    : QObject(parent)
    , m_options(std::move(options))
{
    Q_ASSERT_X(!s_instance, "ListenBrainz", "only one ListenBrainz may exist");
    s_instance = this;
    if (!m_options.openUrl)
        m_options.openUrl = [](const QUrl &url) { QDesktopServices::openUrl(url); };
    // The token's store: injected probe (tests), fixed store (tests), or the real system probe
    // with QSettings secrets/backend (overridden by MMM_SECRET_BACKEND if set).
    if (m_options.secretStoreProbe) {
        m_probe = *m_options.secretStoreProbe;
        if (m_options.persistSettings) {
            const QString preference = QSettings().value(QStringLiteral("secrets/backend")).toString();
            m_secretPreference = mmm::parseSecretBackendPreference(preference);
        }
        m_keyringAvailable = m_probe.keyringAvailable ? m_probe.keyringAvailable() : false;
        m_passAvailable = m_probe.passAvailable ? m_probe.passAvailable() : false;
        if (!m_options.secrets)
            m_options.secrets = mmm::chooseSecretStore(m_secretPreference, m_probe);
    } else if (m_options.secrets) {
        const auto fixed = m_options.secrets;
        m_probe.keyringAvailable = [fixed] { return fixed->backend() == mmm::SecretBackend::Keyring; };
        m_probe.passAvailable = [fixed] { return fixed->backend() == mmm::SecretBackend::Pass; };
        m_probe.makeKeyring = [fixed] { return fixed; };
        m_probe.makePass = [fixed] { return fixed; };
        m_probe.makeMemory = [] { return std::make_shared<mmm::MemorySecretStore>(); };
        m_keyringAvailable = fixed->backend() == mmm::SecretBackend::Keyring;
        m_passAvailable = fixed->backend() == mmm::SecretBackend::Pass;
        switch (fixed->backend()) {
        case mmm::SecretBackend::Keyring:
            m_secretPreference = mmm::SecretBackendPreference::Keyring;
            break;
        case mmm::SecretBackend::Pass:
            m_secretPreference = mmm::SecretBackendPreference::Pass;
            break;
        case mmm::SecretBackend::Memory:
            m_secretPreference = mmm::SecretBackendPreference::Memory;
            break;
        }
    } else {
        m_probe = mmm::defaultSecretStoreProbe();
        if (const auto env = mmm::secretBackendEnvOverride()) {
            m_secretPreference = *env;
            m_secretBackendOverridden = true;
        } else if (m_options.persistSettings) {
            const QString preference = QSettings().value(QStringLiteral("secrets/backend")).toString();
            m_secretPreference = mmm::parseSecretBackendPreference(preference);
        }
        m_options.secrets = mmm::chooseSecretStore(m_secretPreference, m_probe);
    }
    mmm::Scrobbler::Options so;
    so.databasePath = m_options.databasePath;
    so.secrets = m_options.secrets;
    so.baseUrl = m_options.baseUrl;
    so.watchNetwork = m_options.watchNetwork;
    m_s = std::make_unique<mmm::Scrobbler>(so);

    connect(m_s.get(), &mmm::Scrobbler::changed, this, [this] {
        Q_EMIT changed();
        Q_EMIT statusChanged();
    });
    connect(m_s.get(), &mmm::Scrobbler::queueChanged, this, [this] {
        Q_EMIT queueChanged();
        Q_EMIT statusChanged();
    });
    connect(m_s.get(), &mmm::Scrobbler::settingsChanged, this, &ListenBrainz::save);

    // The plays: what PlaybackController starts, what the Player does with them.
    mmm::PlaybackController *pc = m_options.playback;
    if (!pc && Playback::instance())
        pc = Playback::instance()->controller();
    Q_ASSERT_X(pc, "ListenBrainz", "construct Playback before ListenBrainz (or pass a PlaybackController)");
    if (pc) {
        auto *player = pc->player();
        const auto playing = [player] { return player->playbackState() == mmm::Player::PlaybackState::Playing; };
        connect(pc, &mmm::PlaybackController::playStarted, this, [this, pc, playing] {
            if (const mmm::TrackRow *t = pc->currentTrack())
                m_s->playStarted(*t, playing());
        });
        connect(pc, &mmm::PlaybackController::currentTrackRetagged, this, [this, pc] {
            if (const mmm::TrackRow *t = pc->currentTrack())
                m_s->playRetagged(*t);
        });
        connect(pc, &mmm::PlaybackController::currentTrackChanged, this, [this, pc] {
            if (!pc->currentTrack())
                m_s->playEnded();
        });
        connect(player, &mmm::Player::playbackStateChanged, this, [this](mmm::Player::PlaybackState state) {
            m_s->playingChanged(state == mmm::Player::PlaybackState::Playing);
        });
        connect(player, &mmm::Player::durationChanged, this, [this](qint64 ms) { m_s->playDurationChanged(ms); });
    }

    if (m_options.persistSettings) {
        QSettings settings;
        const QString user = settings.value(QStringLiteral("listenbrainz/user")).toString();
        const bool enabled = settings.value(QStringLiteral("listenbrainz/enabled"), false).toBool();
        if (!user.isEmpty() && m_secretPreference != mmm::SecretBackendPreference::Memory)
            m_s->restore(user, enabled);
    }
}

ListenBrainz::~ListenBrainz()
{
    m_s.reset(); // counts the playing track if it's due, before Playback goes
    s_instance = nullptr;
}

ListenBrainz *ListenBrainz::instance()
{
    return s_instance;
}

ListenBrainz *ListenBrainz::create(QQmlEngine *, QJSEngine *engine)
{
    Q_ASSERT_X(s_instance, "ListenBrainz", "construct ListenBrainz before the QML engine");
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    Q_UNUSED(engine)
    return s_instance;
}

void ListenBrainz::save()
{
    if (!m_options.persistSettings)
        return;
    QSettings settings;
    if (!m_secretBackendOverridden)
        settings.setValue(QStringLiteral("secrets/backend"), mmm::secretBackendPreferenceName(m_secretPreference));
    // Session-only doesn't keep the token across restarts, so don't leave a user behind that would
    // look expired on next launch.
    const bool persistent = m_secretPreference != mmm::SecretBackendPreference::Memory;
    settings.setValue(QStringLiteral("listenbrainz/user"), persistent ? m_s->user() : QString());
    settings.setValue(QStringLiteral("listenbrainz/enabled"), persistent ? m_s->isEnabled() : false);
}

QString ListenBrainz::state() const
{
    switch (m_s->account()) {
    case mmm::Scrobbler::Account::Disconnected:
        return QStringLiteral("disconnected");
    case mmm::Scrobbler::Account::Unlocking:
        return QStringLiteral("unlocking");
    case mmm::Scrobbler::Account::Locked:
        return QStringLiteral("locked");
    case mmm::Scrobbler::Account::Checking:
        return QStringLiteral("checking");
    case mmm::Scrobbler::Account::Connected:
        return QStringLiteral("connected");
    case mmm::Scrobbler::Account::Expired:
        return QStringLiteral("expired");
    }
    return {};
}

QString ListenBrainz::errorText() const
{
    if (!m_s->keyringError().isEmpty()) {
        const auto backend = m_s->secretStore()->backend();
        if (backend == mmm::SecretBackend::Pass)
            return QStringLiteral("Can't use pass: %1").arg(m_s->keyringError());
        if (backend == mmm::SecretBackend::Keyring)
            return QStringLiteral("The keyring can't be used: %1").arg(m_s->keyringError());
        return m_s->keyringError();
    }
    return m_s->lastError();
}

QString ListenBrainz::statusText() const
{
    const int n = m_s->queued();
    const QString waiting = n == 1 ? QStringLiteral("1 listen waiting") : QStringLiteral("%1 listens waiting").arg(n);
    switch (m_s->account()) {
    case mmm::Scrobbler::Account::Connected:
        if (!m_s->isEnabled())
            return QStringLiteral("Paused: plays aren't sent");
        if (n == 0)
            return QStringLiteral("Up to date");
        return m_s->isRetrying() ? waiting + QStringLiteral(": retrying automatically") : waiting;
    case mmm::Scrobbler::Account::Unlocking:
        return n > 0 ? QStringLiteral("Unlocking saved token… (%1)").arg(waiting)
                     : QStringLiteral("Unlocking saved token…");
    case mmm::Scrobbler::Account::Locked:
        return n > 0 ? QStringLiteral("Saved token is locked (%1)").arg(waiting)
                     : QString();
    case mmm::Scrobbler::Account::Expired:
        if (m_s->tokenRejected())
            return n > 0 ? QStringLiteral("The token stopped working: connect again (%1)").arg(waiting)
                         : QStringLiteral("The token stopped working: connect again");
        return n > 0 ? QStringLiteral("No saved token found (%1)").arg(waiting)
                     : QString();
    default:
        return n > 0 ? waiting : QString();
    }
}

QString ListenBrainz::toolTip() const
{
    switch (m_s->account()) {
    case mmm::Scrobbler::Account::Connected: {
        QString t = m_s->isEnabled() ? QStringLiteral("ListenBrainz: submitting as %1").arg(m_s->user())
                                     : QStringLiteral("ListenBrainz: off (%1)").arg(m_s->user());
        if (const int n = m_s->queued(); n > 0)
            t += QStringLiteral(", %1 waiting").arg(n);
        return t;
    }
    case mmm::Scrobbler::Account::Unlocking:
        return QStringLiteral("ListenBrainz: unlocking saved token…");
    case mmm::Scrobbler::Account::Locked:
        return QStringLiteral("ListenBrainz: token locked (%1). Click to unlock or change storage").arg(m_s->user());
    case mmm::Scrobbler::Account::Expired:
        return m_s->tokenRejected()
            ? QStringLiteral("ListenBrainz: the token stopped working. Click to connect again")
            : QStringLiteral("ListenBrainz: saved token not found. Click to set up");
    case mmm::Scrobbler::Account::Disconnected:
        return QStringLiteral("ListenBrainz: not connected. Click to set up");
    case mmm::Scrobbler::Account::Checking:
        return QStringLiteral("ListenBrainz: checking the token…");
    }
    return {};
}

bool ListenBrainz::canUnlock() const
{
    if (m_secretPreference == mmm::SecretBackendPreference::Memory)
        return false;
    return m_s->account() == mmm::Scrobbler::Account::Locked && !m_s->user().isEmpty();
}

QString ListenBrainz::unlockButtonText() const
{
    const auto active = m_s->secretStore()->backend();
    if (m_secretPreference == mmm::SecretBackendPreference::Pass || active == mmm::SecretBackend::Pass)
        return QStringLiteral("Unlock with pass");
    if (m_secretPreference == mmm::SecretBackendPreference::Keyring)
        return QStringLiteral("Unlock system keyring");
    return QStringLiteral("Unlock saved token");
}

QString ListenBrainz::secretStoreHint() const
{
    const auto active = m_s->secretStore()->backend();
    const QString passEntry = m_s->secretStore()->entryLocation(QString::fromLatin1(mmm::Scrobbler::kTokenKey));
    QString hint;
    switch (m_secretPreference) {
    case mmm::SecretBackendPreference::Auto:
        if (active == mmm::SecretBackend::Pass) {
            hint = QStringLiteral("Currently using pass (%1).").arg(passEntry);
        } else if (m_passAvailable) {
            hint = QStringLiteral("Uses your system keyring, falling back to pass if unavailable.");
        } else if (m_keyringAvailable) {
            hint = QStringLiteral("Uses your system keyring (KWallet or Secret Service).");
        } else {
            hint = QStringLiteral("No system keyring or pass store was detected. Choose Session only to connect without saving.");
        }
        break;
    case mmm::SecretBackendPreference::Keyring:
        hint = m_keyringAvailable
            ? QStringLiteral("Saved in your system keyring (KWallet or Secret Service).")
            : QStringLiteral("No system keyring was detected on this session.");
        break;
    case mmm::SecretBackendPreference::Pass:
        hint = m_passAvailable
            ? QStringLiteral("Saved encrypted in pass (%1).").arg(passEntry)
            : QStringLiteral("pass wasn't found or has no .gpg-id store yet.");
        break;
    case mmm::SecretBackendPreference::Memory:
        hint = QStringLiteral("Kept in memory only — you'll need to paste your token again next launch.");
        break;
    }
    if (m_secretBackendOverridden)
        hint += QStringLiteral(" (Set by MMM_SECRET_BACKEND.)");
    return hint;
}

void ListenBrainz::setSecretBackend(const QString &backend)
{
    if (m_secretBackendOverridden)
        return;
    const auto pref = mmm::parseSecretBackendPreference(backend);
    if (pref == m_secretPreference)
        return;
    m_secretPreference = pref;
    m_options.secrets = mmm::chooseSecretStore(m_secretPreference, m_probe);
    m_s->setSecretStore(m_options.secrets);
    Q_EMIT changed();
    Q_EMIT statusChanged();
}

void ListenBrainz::refreshSecretStoreAvailability()
{
    if (m_secretBackendOverridden)
        return;
    const bool kr = m_probe.keyringAvailable ? m_probe.keyringAvailable() : false;
    const bool ps = m_probe.passAvailable ? m_probe.passAvailable() : false;
    if (kr != m_keyringAvailable || ps != m_passAvailable) {
        m_keyringAvailable = kr;
        m_passAvailable = ps;
        Q_EMIT changed();
    }
}

void ListenBrainz::openTokenPage()
{
    m_options.openUrl(mmm::ListenBrainzClient::tokenPageUrl());
}
