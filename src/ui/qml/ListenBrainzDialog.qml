// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ListenBrainz (M14 / #1): connect an account (paste the user token from the ListenBrainz
// settings page), choose where the token is stored (Auto, system keyring, pass, or session-only),
// unlock a locked/cancelled store without re-pasting, switch submitting on / off, and see what's
// waiting to be sent. Main owns it; it owns its keys (a text field). Esc closes it.
Dialog {
    id: root

    readonly property string account: ListenBrainz.state
    readonly property bool setup: account !== "connected"
    readonly property bool busy: account === "checking" || account === "unlocking"
    readonly property int storageIndex: {
        const v = ListenBrainz.secretBackend;
        return v === "keyring" ? 1 : v === "pass" ? 2 : v === "memory" ? 3 : 0;
    }

    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: Overlay.overlay
    width: Math.min(540, Overlay.overlay ? Overlay.overlay.width - 2 * Theme.spaceXL : 540)
    padding: Theme.spaceLG
    title: qsTr("ListenBrainz")

    function tryConnect() {
        if (tokenField.text.trim() !== "")
            ListenBrainz.connectAccount(tokenField.text);
    }

    function syncFocus() {
        if (!opened)
            return;
        if (account === "connected" || busy) {
            body.forceActiveFocus();
        } else if (ListenBrainz.canUnlock) {
            unlockButton.forceActiveFocus();
        } else {
            tokenField.forceActiveFocus();
        }
    }

    // The token isn't kept in the field once it's done its job.
    onOpened: {
        ListenBrainz.refreshSecretStoreAvailability();
        tokenField.text = "";
        Qt.callLater(syncFocus);
    }
    onClosed: tokenField.text = ""
    onAccountChanged: {
        if (account === "connected")
            tokenField.text = "";
        Qt.callLater(syncFocus);
    }

    header: Label {
        text: root.title
        padding: Theme.spaceLG
        bottomPadding: 0
        font.pixelSize: Theme.fontTitle
        font.bold: true
    }

    footer: DialogButtonBox {
        Button {
            objectName: "listenbrainzConnectButton"
            visible: root.setup && root.account !== "unlocking"
            enabled: !root.busy && tokenField.text.trim() !== ""
            text: root.account === "checking" ? qsTr("Checking…") : qsTr("Connect")
            highlighted: !ListenBrainz.canUnlock || tokenField.text.trim() !== ""
            onClicked: root.tryConnect()
        }
        Button {
            objectName: "listenbrainzDisconnectButton"
            visible: root.account === "connected" || root.account === "locked" || root.account === "expired"
            text: qsTr("Disconnect")
            onClicked: ListenBrainz.disconnectAccount()
        }
        Button {
            objectName: "listenbrainzCloseButton"
            text: root.busy ? qsTr("Cancel") : qsTr("Close")
            onClicked: {
                if (root.account === "checking")
                    ListenBrainz.cancelConnect();
                else if (root.account === "unlocking")
                    ListenBrainz.cancelUnlock();
                else
                    root.close();
            }
        }
    }

    contentItem: ColumnLayout {
        id: body
        spacing: Theme.spaceSM

        // --- Unlocking (waiting on pass pinentry or system keyring prompt) ---
        RowLayout {
            objectName: "listenbrainzUnlockingRow"
            Layout.fillWidth: true
            visible: root.account === "unlocking"
            spacing: Theme.spaceSM

            BusyIndicator {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                running: root.account === "unlocking"
            }
            Label {
                Layout.fillWidth: true
                text: ListenBrainz.user !== ""
                    ? qsTr("Unlocking saved token for %1…").arg(ListenBrainz.user)
                    : qsTr("Unlocking saved token…")
                wrapMode: Text.Wrap
                color: Theme.textPrimary
            }
        }

        // --- Locked (secret store cancelled/failed, or switched to another persistent store) ---
        Rectangle {
            objectName: "listenbrainzLockedCard"
            Layout.fillWidth: true
            visible: root.account === "locked"
            implicitHeight: lockedCol.implicitHeight + 2 * Theme.spaceMD
            radius: Theme.radiusMedium
            color: Theme.surfaceElevated
            border.color: Theme.border

            ColumnLayout {
                id: lockedCol
                anchors.fill: parent
                anchors.margins: Theme.spaceMD
                spacing: Theme.spaceSM

                Label {
                    objectName: "listenbrainzLockedTitle"
                    Layout.fillWidth: true
                    text: qsTr("Saved account: %1").arg(ListenBrainz.user)
                    font.bold: true
                    color: Theme.textPrimary
                }
                Label {
                    Layout.fillWidth: true
                    text: ListenBrainz.canUnlock
                        ? qsTr("The saved token couldn't be read. Retry unlocking it, choose a different token store below, or paste your token again.")
                        : qsTr("Session-only storage doesn't keep tokens across restarts. Choose a persistent store to unlock, or paste your token below.")
                    wrapMode: Text.Wrap
                    color: Theme.textSecondary
                }
                RowLayout {
                    visible: ListenBrainz.canUnlock
                    spacing: Theme.spaceSM

                    Button {
                        id: unlockButton
                        objectName: "listenbrainzUnlockButton"
                        text: ListenBrainz.unlockButtonText
                        highlighted: tokenField.text.trim() === ""
                        onClicked: ListenBrainz.unlock()
                    }
                }
            }
        }

        // --- Expired (rejected by ListenBrainz, or missing from the chosen store) ---
        Label {
            objectName: "listenbrainzExpired"
            Layout.fillWidth: true
            visible: root.account === "expired"
            text: ListenBrainz.tokenRejected
                ? qsTr("ListenBrainz no longer accepts the saved token for %1. Paste your current one to send what's waiting.").arg(ListenBrainz.user)
                : qsTr("No saved token was found for %1 in the chosen store. Paste your user token below, or choose another store.").arg(ListenBrainz.user)
            wrapMode: Text.Wrap
            color: Theme.errorText
        }

        // --- Connected ---
        Label {
            objectName: "listenbrainzUser"
            Layout.fillWidth: true
            visible: root.account === "connected"
            text: qsTr("Connected as %1").arg(ListenBrainz.user)
            font.bold: true
        }
        Switch {
            objectName: "listenbrainzEnabledSwitch"
            visible: root.account === "connected"
            text: qsTr("Submit what I play")
            checked: ListenBrainz.enabled
            onToggled: ListenBrainz.enabled = checked
        }
        Label {
            objectName: "listenbrainzLastListen"
            Layout.fillWidth: true
            visible: root.account === "connected" && ListenBrainz.lastListen !== ""
            text: qsTr("Last listen: %1").arg(ListenBrainz.lastListen)
            elide: Text.ElideRight
            color: Theme.textSecondary
        }

        // --- Token storage preference (always accessible) ---
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceXS
            Layout.bottomMargin: Theme.spaceXS
            implicitHeight: 1
            visible: root.account === "connected" || root.account === "locked" || root.account === "expired"
            color: Theme.borderSubtle
        }
        Label {
            text: qsTr("Token storage")
            font.pixelSize: Theme.fontSmall
            color: Theme.textSecondary
        }
        ComboBox {
            id: storageBox
            objectName: "listenbrainzStorageBox"
            Layout.fillWidth: true
            enabled: !root.busy && !ListenBrainz.secretBackendOverridden
            textRole: "text"
            valueRole: "value"
            model: [
                { text: qsTr("Auto (system keyring, then pass)"), value: "auto" },
                {
                    text: ListenBrainz.keyringAvailable
                        ? qsTr("System keyring (KWallet / Secret Service)")
                        : qsTr("System keyring (not detected)"),
                    value: "keyring"
                },
                {
                    text: ListenBrainz.passAvailable
                        ? qsTr("pass (password store)")
                        : qsTr("pass (not set up)"),
                    value: "pass"
                },
                { text: qsTr("Session only (don't save)"), value: "memory" }
            ]
            currentIndex: root.storageIndex
            onActivated: index => ListenBrainz.setSecretBackend(String(valueAt(index)))
        }
        Label {
            objectName: "listenbrainzStoreHint"
            Layout.fillWidth: true
            text: ListenBrainz.secretStoreHint
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            color: Theme.textSecondary
        }

        // --- Paste a token (disconnected, locked, expired, checking) ---
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceXS
            Layout.bottomMargin: Theme.spaceXS
            implicitHeight: 1
            visible: root.setup && root.account !== "unlocking"
            color: Theme.borderSubtle
        }
        Label {
            Layout.fillWidth: true
            visible: root.setup && root.account !== "unlocking"
            text: qsTr("Paste your ListenBrainz user token. It's on your "
                       + "<a href=\"settings\">ListenBrainz settings page</a> "
                       + "(sign in, or create a free account, first).")
            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            color: Theme.textSecondary
            onLinkActivated: ListenBrainz.openTokenPage()
        }
        Label {
            visible: root.setup && root.account !== "unlocking"
            text: qsTr("User token")
            font.pixelSize: Theme.fontSmall
            color: Theme.textSecondary
        }
        TextField {
            id: tokenField
            objectName: "listenbrainzTokenField"
            Layout.fillWidth: true
            visible: root.setup && root.account !== "unlocking"
            enabled: !root.busy
            echoMode: TextInput.Password
            font.family: Theme.fontMono
            onAccepted: root.tryConnect()
        }

        // --- Always: what's waiting, what went wrong ---
        RowLayout {
            Layout.fillWidth: true
            visible: ListenBrainz.statusText !== ""
            Label {
                objectName: "listenbrainzStatus"
                Layout.fillWidth: true
                text: ListenBrainz.statusText
                wrapMode: Text.Wrap
                color: Theme.textSecondary
            }
            Button {
                objectName: "listenbrainzRetryButton"
                visible: root.account === "connected" && ListenBrainz.enabled && ListenBrainz.queued > 0
                text: qsTr("Retry now")
                onClicked: ListenBrainz.retryNow()
            }
        }
        Label {
            objectName: "listenbrainzError"
            Layout.fillWidth: true
            visible: ListenBrainz.errorText !== ""
            text: ListenBrainz.errorText
            wrapMode: Text.Wrap
            color: Theme.errorText
        }
    }
}
