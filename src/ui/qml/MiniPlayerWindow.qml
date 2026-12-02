// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// M17: Compact floating mini-player window.
// - Full mode: physically matches the MD Visualizer's portable MiniDisc player (`MdPlayer`),
//   floating frameless on a transparent window with its sheared side LCD (2-bar level meter,
//   track number, elapsed / remaining / scrolling title), bezel controls (DISPLAY, VOL −/+,
//   STOP, PAUSE, jog lever, OPEN slide), and spinning MiniDisc cartridge visible under the
//   smoked translucent lid.
// - Windowshade mode (`shaded: true`, double-click lid/bar, shade button, or `s`): collapses
//   to a 384 × 34 px Winamp-style single-row transport + LCD bar.
// Frameless and draggable via Window.startSystemMove(), with Qt.WindowStaysOnTopHint (X11)
// and distinct title "MaxiDisc Mini" for KDE KWin Wayland window rules (docs/mini-player-kde.md).
// Animations and spectrum analysis pause whenever the window is hidden, minimised, or shaded.
ApplicationWindow {
    id: miniWin

    // True when the mini-player itself is visible and not minimised.
    readonly property bool windowShown: visible && visibility !== Window.Minimized && visibility !== Window.Hidden
    // True when the full MD player (spinning disc, side LCD meter & marquee) is actually on screen.
    readonly property bool deckVisible: windowShown && !shaded

    property bool shaded: false
    property bool showRemaining: false

    // Live disc mirrored from Playback (stays seated on Stop until ejected via the OPEN slide).
    property var currentDisc: null
    property bool ejected: false
    property real lidOpen: 0

    readonly property int fullWidth: mdPlayer.totalW + 4
    readonly property int fullHeight: mdPlayer.totalH + 4
    readonly property int shadeWidth: 384
    readonly property int shadeHeight: 34

    // Expose inner widgets for tests (Qt 6.8 aliases allow at most two segments, so use a typed property for disc).
    readonly property alias player: mdPlayer
    readonly property SpinningDisc disc: mdPlayer.loadedCartridge.disc
    readonly property alias sideLcd: mdPlayer.lcd

    readonly property string marqueeLabel: !Playback.hasTrack ? qsTr("NOT PLAYING")
        : Playback.artist !== "" ? Playback.title + " — " + Playback.artist : Playback.title

    signal expandRequested()
    signal closeRequested()

    function formatClock(ms: real): string {
        const total = Math.max(0, Math.floor(ms / 1000));
        const m = Math.floor(total / 60);
        const s = total % 60;
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s;
    }

    function clockText(): string {
        if (!Playback.hasTrack)
            return "--:--";
        if (showRemaining)
            return "-" + formatClock(Math.max(0, Playback.duration - Playback.position));
        return formatClock(Playback.position);
    }

    function syncDiscFromPlayback() {
        if (!Playback.hasTrack)
            return;
        currentDisc = {
            kind: "album",
            id: Playback.currentAlbumId,
            title: Playback.album !== "" ? Playback.album : Playback.title,
            artist: Playback.artist,
            coverUrl: Playback.coverUrl
        };
        ejected = false;
        setLid(0);
    }

    function setLid(target: real) {
        lidAnim.stop();
        if (!deckVisible) {
            lidOpen = target;
            return;
        }
        lidAnim.to = target;
        lidAnim.start();
    }

    function handlePlayPause() {
        if (Playback.hasTrack || Playback.queue.count > 0) {
            ejected = false;
            setLid(0);
            Playback.playPause();
        } else if (currentDisc && currentDisc.id > 0) {
            ejected = false;
            setLid(0);
            Playback.playItem("album", currentDisc.id);
        }
    }

    // OPEN slide: stop and pop the lid open; slide again when already open/empty to expand to Main.
    function handleOpenSlide() {
        if (!ejected && (Playback.hasTrack || currentDisc !== null)) {
            Playback.stop();
            ejected = true;
            setLid(0.85);
        } else {
            expandRequested();
        }
    }

    function handleAction(action: int) {
        switch (action) {
        case KeyRouter.PlayPause:
            handlePlayPause();
            return;
        case KeyRouter.NextTrack:
            Playback.next();
            return;
        case KeyRouter.PreviousTrack:
            Playback.previous();
            return;
        case KeyRouter.VolumeDown:
            Playback.volume = Math.max(0, Playback.volume - 0.05);
            return;
        case KeyRouter.VolumeUp:
            Playback.volume = Math.min(1, Playback.volume + 0.05);
            return;
        case KeyRouter.Eject:
            handleOpenSlide();
            return;
        case KeyRouter.Skip: // `s` toggles classic Winamp windowshade mode
            shaded = !shaded;
            return;
        case KeyRouter.Back:
        case KeyRouter.MountToggle: // `m` returns to main window
        case KeyRouter.ToggleMiniPlayer: // `Ctrl+M` returns to main window
            expandRequested();
            return;
        }
    }

    // Distinct title so KDE KWin rules can match only the mini-player ("MaxiDisc Mini").
    // Clear transientParent so Wayland / KWin treats this as an independent Normal Window
    // rather than a transient dialog attached to the hidden Main window.
    title: "MaxiDisc Mini"
    transientParent: null
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    width: shaded ? shadeWidth : fullWidth
    height: shaded ? shadeHeight : fullHeight
    minimumWidth: shaded ? shadeWidth : fullWidth
    maximumWidth: shaded ? shadeWidth : fullWidth
    minimumHeight: shaded ? shadeHeight : fullHeight
    maximumHeight: shaded ? shadeHeight : fullHeight
    color: "transparent"

    // Match Main.qml's dark Fusion palette so ToolTips render dark on this separate window.
    palette {
        window: Theme.bg
        windowText: Theme.textPrimary
        base: Theme.surfaceInset
        alternateBase: Theme.surface
        text: Theme.textPrimary
        placeholderText: Theme.textMuted
        button: Theme.surfaceElevated
        buttonText: Theme.textPrimary
        brightText: Theme.focusRing
        highlight: Theme.accent
        highlightedText: Theme.onAccent
        link: Theme.accent
        light: Theme.borderStrong
        midlight: Theme.border
        mid: Theme.border
        dark: Theme.surfaceInset
        shadow: "black"
        toolTipBase: Theme.surfaceElevated
        toolTipText: Theme.textPrimary
        disabled.windowText: Theme.textMuted
        disabled.text: Theme.textMuted
        disabled.buttonText: Theme.textMuted
        disabled.button: Theme.surface
    }

    Component.onCompleted: {
        transientParent = null;
        syncDiscFromPlayback();
    }

    Connections {
        target: Playback
        function onCurrentChanged() {
            miniWin.syncDiscFromPlayback();
        }
        function onStateChanged() {
            if (Playback.playing)
                miniWin.syncDiscFromPlayback();
        }
    }

    NumberAnimation {
        id: lidAnim
        target: miniWin
        property: "lidOpen"
        duration: 240
        easing.type: Easing.OutCubic
    }

    KeyRouter {
        id: miniKeys
        window: miniWin
        onTriggered: (action) => miniWin.handleAction(action)
    }

    // Compact beveled transport button for Windowshade mode.
    component ShadeButton: AbstractButton {
        id: shadeBtn
        property string glyphName: ""
        property bool activeAccent: false
        property string tipText: ""

        implicitWidth: 20
        implicitHeight: 20
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        opacity: enabled ? 1.0 : 0.4

        ToolTip.visible: hovered && tipText !== ""
        ToolTip.text: tipText
        ToolTip.delay: 600

        background: Rectangle {
            color: shadeBtn.down ? Theme.miniButtonPressed
                 : shadeBtn.hovered ? Theme.miniButtonHover : Theme.miniButtonFace
            border.width: 1
            border.color: Theme.miniBevelDark
            radius: 2

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 1
                height: 1
                color: shadeBtn.down ? Theme.miniBevelDark : Theme.miniBevelLight
            }
            Rectangle {
                visible: shadeBtn.activeAccent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 3
                anchors.rightMargin: 3
                anchors.bottomMargin: 1
                height: 2
                radius: 1
                color: Theme.accent
            }
        }

        contentItem: Item {
            Glyph {
                visible: shadeBtn.glyphName !== ""
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: shadeBtn.glyphName === "play" ? 1 : 0
                name: shadeBtn.glyphName
                size: Math.min(shadeBtn.width, shadeBtn.height) * 0.56
                color: shadeBtn.activeAccent ? Theme.accent : Theme.textPrimary
            }
        }
    }

    // Compact window control button (shade / expand / close), shared across both modes.
    component TitleButton: AbstractButton {
        id: titleBtn
        property string glyphName: "close"
        property string tipText: ""

        implicitWidth: 16
        implicitHeight: 14
        focusPolicy: Qt.NoFocus
        hoverEnabled: true

        ToolTip.visible: hovered && tipText !== ""
        ToolTip.text: tipText
        ToolTip.delay: 600

        background: Rectangle {
            color: titleBtn.down ? Theme.miniButtonPressed
                 : titleBtn.hovered ? Theme.miniButtonHover
                 : miniWin.shaded ? Theme.miniButtonFace : Theme.mdPlayerKey
            border.width: 1
            border.color: miniWin.shaded ? Theme.miniBevelDark : Theme.mdPlayerKeyRim
            radius: miniWin.shaded ? 1 : 2

            Rectangle {
                visible: miniWin.shaded
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 1
                height: 1
                color: titleBtn.down ? Theme.miniBevelDark : Theme.miniBevelLight
            }
        }

        contentItem: Glyph {
            anchors.centerIn: parent
            name: titleBtn.glyphName
            size: 10
            color: titleBtn.hovered ? Theme.accent : Theme.textSecondary
        }
    }

    // ---- Full mode: physical MD Visualizer portable MiniDisc player ----
    Item {
        id: mdPlayerHost
        objectName: "miniMdPlayerHost"
        visible: !miniWin.shaded
        anchors.fill: parent

        // Dragging anywhere on the body/side panel moves the floating player.
        DragHandler {
            target: null
            onActiveChanged: if (active) miniWin.startSystemMove()
        }

        MdPlayer {
            id: mdPlayer
            objectName: "miniMdPlayer"
            anchors.centerIn: parent
            bodyH: 240
            disc: miniWin.currentDisc
            discVisible: miniWin.currentDisc !== null && !miniWin.ejected
            lidOpen: miniWin.lidOpen
            animationsEnabled: miniWin.deckVisible
            discTurning: Playback.playing
            discPaused: Playback.paused
            onPlayPauseRequested: miniWin.handlePlayPause()
            onEjectRequested: miniWin.handleOpenSlide()
        }

        // Lid interaction overlay (avoids the bezel keys, jog lever, and OPEN slide):
        // drag to move, double-click to collapse into Windowshade mode.
        Item {
            id: lidSurface
            objectName: "miniLidDragArea"
            x: mdPlayer.x + mdPlayer.sideW + mdPlayer.bezelW + 24
            y: mdPlayer.y + mdPlayer.topSpace
            width: mdPlayer.lidW - 24
            height: mdPlayer.h

            DragHandler {
                target: null
                onActiveChanged: if (active) miniWin.startSystemMove()
            }
            TapHandler {
                onDoubleTapped: miniWin.shaded = true
            }
        }
    }

    // ---- Windowshade mode: 384 × 34 px classic Winamp compact strip ----
    Rectangle {
        id: shadeBar
        objectName: "miniTitlebar"
        visible: miniWin.shaded
        anchors.fill: parent
        color: Theme.miniChassis
        border.width: 1
        border.color: Theme.miniBevelDark

        Item {
            anchors.fill: parent
            DragHandler {
                target: null
                onActiveChanged: if (active) miniWin.startSystemMove()
            }
            TapHandler {
                onDoubleTapped: miniWin.shaded = false
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 1
            height: 1
            color: Theme.miniBevelLight
        }
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 1
            width: 1
            color: Theme.miniBevelLight
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            color: Theme.miniTitlebar

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 60 // room for shared window buttons on the right
                spacing: 5

                // Amber status LED.
                Rectangle {
                    objectName: "miniStatusLed"
                    Layout.preferredWidth: 6
                    Layout.preferredHeight: 6
                    Layout.alignment: Qt.AlignVCenter
                    radius: 3
                    color: Playback.playing ? Theme.accent
                         : Playback.paused ? Theme.accentMuted : Theme.miniLedOff
                }

                // Inline transport buttons.
                Row {
                    spacing: 2
                    Layout.alignment: Qt.AlignVCenter

                    ShadeButton {
                        objectName: "shadePrevButton"
                        glyphName: "prev"
                        enabled: Playback.canGoPrevious
                        tipText: qsTr("Previous (Ctrl+←)")
                        onClicked: Playback.previous()
                    }
                    ShadeButton {
                        objectName: "shadePlayPauseButton"
                        implicitWidth: 22
                        glyphName: Playback.playing ? "pause" : "play"
                        activeAccent: Playback.playing
                        enabled: Playback.hasTrack || Playback.queue.count > 0 || (miniWin.currentDisc !== null && miniWin.currentDisc.id > 0)
                        tipText: Playback.playing ? qsTr("Pause (Space)") : qsTr("Play (Space)")
                        onClicked: miniWin.handlePlayPause()
                    }
                    ShadeButton {
                        objectName: "shadeStopButton"
                        glyphName: "stop"
                        enabled: Playback.hasTrack
                        tipText: qsTr("Stop")
                        onClicked: Playback.stop()
                    }
                    ShadeButton {
                        objectName: "shadeNextButton"
                        glyphName: "next"
                        enabled: Playback.canGoNext
                        tipText: qsTr("Next (Ctrl+→)")
                        onClicked: Playback.next()
                    }
                }

                // Compact recessed LCD readout (clock + track title).
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 22
                    Layout.alignment: Qt.AlignVCenter
                    color: Theme.miniLcdBg
                    border.width: 1
                    border.color: Theme.miniLcdBorder
                    radius: 2

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 5
                        anchors.rightMargin: 5
                        spacing: 5

                        Label {
                            objectName: "shadeTimeLabel"
                            text: miniWin.clockText()
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontSmall
                            font.bold: true
                            color: Playback.hasTrack ? Theme.accent : Theme.textMuted

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: miniWin.showRemaining = !miniWin.showRemaining
                            }
                        }
                        Label {
                            objectName: "shadeTrackLabel"
                            Layout.fillWidth: true
                            text: miniWin.marqueeLabel
                            elide: Text.ElideRight
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontMicro
                            color: Playback.hasTrack ? Theme.textPrimary : Theme.textMuted
                        }
                    }
                }
            }
        }
    }

    // ---- Shared window controls (top-right corner of the MD lid in full mode, right end in Windowshade) ----
    Item {
        id: windowControls
        z: 20
        width: controlsRow.implicitWidth
        height: controlsRow.implicitHeight
        x: miniWin.shaded
           ? miniWin.width - width - 6
           : mdPlayer.x + mdPlayer.sideW + mdPlayer.faceW - width - 9
        y: miniWin.shaded
           ? Math.round((miniWin.height - height) / 2)
           : mdPlayer.y + mdPlayer.topSpace + Math.max(4, Math.round((mdPlayer.winY - height) / 2))
        opacity: miniWin.shaded || ctrlHover.hovered ? 1.0 : 0.55

        HoverHandler {
            id: ctrlHover
        }

        Row {
            id: controlsRow
            spacing: 2

            TitleButton {
                objectName: "miniShadeButton"
                glyphName: miniWin.shaded ? "unshade" : "shade"
                tipText: miniWin.shaded ? qsTr("Expand MD player (s)") : qsTr("Windowshade mode (s)")
                onClicked: miniWin.shaded = !miniWin.shaded
            }
            TitleButton {
                objectName: "miniExpandButton"
                glyphName: "expand"
                tipText: qsTr("Return to full window (Esc / m)")
                onClicked: miniWin.expandRequested()
            }
            TitleButton {
                objectName: "miniCloseButton"
                glyphName: "close"
                tipText: qsTr("Quit MaxiDisc")
                onClicked: miniWin.closeRequested()
            }
        }
    }
}
