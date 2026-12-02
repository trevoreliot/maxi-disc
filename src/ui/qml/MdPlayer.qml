// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// Portable MiniDisc player (V3 MD Visualizer & M17 floating Mini-Player): Obsidian & Amber
// flagship Hi-MD finish in flat 2D (no third-party marks). Satin brushed magnesium body & lid
// frame with a silver-beveled smoked-glass disc window, glossy piano-black key bezel, mirror-
// chrome seam rail, domed keys, brushed-aluminum split rocker with amber play LED, glowing
// amber status LED + warm amber side OLED (Matrix4x4 oblique shear), and a bottom-left track
// scrub / shuttle jog wheel (scroll or drag to seek ±5 s; click top / mid / bottom for
// previous / play-pause / next). Everything scales from `bodyH`.
Item {
    id: root

    property real bodyH: 240
    property var disc: null          // loaded disc: { kind, id, title, coverUrl, ... }
    property bool discVisible: false // the cartridge seated in the bay
    property real lidOpen: 0         // 0 shut .. 1 folded back
    property int displayMode: 0      // the OLED: 0 elapsed, 1 remaining, 2 title
    property bool animationsEnabled: true
    property bool discTurning: false // this disc is playing
    property bool discPaused: false

    readonly property real h: Math.round(bodyH)
    readonly property real k: 0.35 // the side panel's shear (its back edge rises k · width)
    readonly property real sideW: Math.round(h * 0.19)
    readonly property real faceW: Math.round(h * 1.02)
    readonly property real rise: Math.round(k * sideW)
    readonly property real tabH: Math.max(4, Math.round(h * 0.048))
    readonly property real topSpace: Math.max(rise, tabH)
    readonly property real jogDrop: Math.round(h * 0.045)
    readonly property real totalW: sideW + faceW
    readonly property real totalH: topSpace + h + jogDrop
    readonly property real bezelW: Math.round(h * 0.125)
    readonly property real lidW: faceW - bezelW
    // Framed viewing window inside the lid (and matching recessed bay underneath).
    readonly property real winX: Math.round(h * 0.105)
    readonly property real winY: Math.round(h * 0.105)
    readonly property real winW: Math.max(40, lidW - winX - Math.round(h * 0.045))
    readonly property real winH: Math.max(40, h - winY - Math.round(h * 0.11))
    readonly property real bayX: bezelW + winX
    readonly property real bayY: winY
    readonly property real bayW: winW
    readonly property real bayH: winH
    readonly property real cartW: Math.min(Math.round(bayW * 0.94), Math.round(bayH * 0.94 * 68 / 72))
    readonly property real cartH: Math.round(cartW * 72 / 68) // a cartridge is 68 × 72 mm
    readonly property alias lcd: lcdDisplay
    readonly property alias loadedCartridge: loaded
    readonly property alias lid: lidPanel

    signal ejectRequested()
    signal playPauseRequested() // the jog's middle (MdDeck plays the disc again if the queue is empty)
    signal interacted()

    // Where a cartridge sits in the bay, and just above it, in `target`'s coordinates.
    function cartridgeRect(target: Item): rect {
        return seat.mapToItem(target, 0, 0, seat.width, seat.height);
    }
    function aboveBayRect(target: Item): rect {
        const r = cartridgeRect(target);
        return Qt.rect(r.x, r.y - Math.round(h * 0.42), r.width, r.height);
    }

    function stepVolume(delta: real) {
        Playback.volume = Math.max(0, Math.min(1, Playback.volume + delta));
    }

    function scrubBy(deltaMs: real) {
        if (!Playback.hasTrack || !Playback.seekable || Playback.duration <= 0)
            return;
        const target = Math.max(0, Math.min(Playback.duration, Playback.position + deltaMs));
        Playback.seek(Math.round(target));
    }

    implicitWidth: totalW
    implicitHeight: totalH

    // Domed glossy round key on the bezel (hit target at least 22 px).
    component RoundKey: Item {
        id: key
        property string tip
        property string glyph
        signal activated()
        x: Math.round((root.bezelW - width) / 2)
        width: Math.max(22, Math.round(root.h * 0.072))
        height: width

        Rectangle {
            anchors.centerIn: parent
            width: Math.round(root.h * 0.072)
            height: width
            radius: width / 2
            border.color: keyHover.hovered ? Theme.mdPlayerPlayLed : Theme.mdPlayerKeyRim
            border.width: 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: keyHover.hovered ? Theme.mdPlayerKeyRim : Theme.mdPlayerKeyHighlight }
                GradientStop { position: 0.45; color: Theme.mdPlayerKey }
                GradientStop { position: 1.0; color: Theme.mdPlayerEdgeDark }
            }

            // Specular jewel highlight crescent on top-left.
            Rectangle {
                x: Math.max(2, Math.round(parent.width * 0.18))
                y: Math.max(1, Math.round(parent.height * 0.12))
                width: Math.max(4, Math.round(parent.width * 0.36))
                height: Math.max(2, Math.round(parent.height * 0.16))
                radius: height / 2
                color: Theme.mdPlayerLidSheen
            }

            Text {
                anchors.centerIn: parent
                text: key.glyph
                color: keyHover.hovered ? Theme.mdPlayerBrandInk : Theme.mdPlayerLabel
                font.pixelSize: Math.max(8, Math.round(parent.width * 0.65))
                font.bold: true
            }
        }
        HoverHandler {
            id: keyHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: {
                root.interacted();
                key.activated();
            }
        }
        ToolTip.visible: keyHover.hovered
        ToolTip.delay: 600
        ToolTip.text: key.tip
    }

    // Machined brushed-aluminum split rocker key (■, ❚❚), with optional amber play LED bar.
    component SilverKey: Item {
        id: skey
        property string tip
        property string glyph
        property bool showLed: false
        property color ledColor: "transparent"
        signal activated()
        x: Math.round((root.bezelW - width) / 2)
        width: Math.max(22, Math.round(root.h * 0.085))
        height: Math.max(22, Math.round(root.h * 0.118))

        Rectangle {
            anchors.centerIn: parent
            width: Math.round(root.h * 0.085)
            height: Math.round(root.h * 0.118)
            radius: 2
            border.color: Theme.mdPlayerMetalDark
            border.width: 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.mdPlayerMetalLight }
                GradientStop { position: 0.5; color: skeyHover.hovered ? Theme.mdPlayerMetalLight : Theme.mdPlayerMetalMid }
                GradientStop { position: 1.0; color: Theme.mdPlayerMetalDark }
            }

            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: skey.showLed ? -1 : 0
                text: skey.glyph
                color: Theme.mdPlayerBezel
                font.pixelSize: Math.max(8, Math.round(parent.width * 0.52))
                font.bold: true
            }

            Rectangle {
                visible: skey.showLed
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 2
                width: Math.max(8, Math.round(parent.width * 0.5))
                height: 2
                radius: 1
                color: skey.ledColor
            }
        }
        HoverHandler {
            id: skeyHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: {
                root.interacted();
                skey.activated();
            }
        }
        ToolTip.visible: skeyHover.hovered
        ToolTip.delay: 600
        ToolTip.text: skey.tip
    }

    // A name printed on the lid's left margin beside its key, running down the edge.
    component Printed: Text {
        property real centerY: 0
        x: root.bezelW + Math.round(root.winX * 0.52) - Math.round(width / 2)
        y: Math.round(centerY - height / 2)
        rotation: 90
        color: Theme.mdPlayerLabel
        font.pixelSize: Math.max(7, Math.round(root.h * 0.031))
        font.bold: true
    }

    Item {
        id: body
        x: Math.round((root.width - root.totalW) / 2)
        y: Math.round((root.height - root.totalH) / 2)
        width: root.totalW
        height: root.totalH

        // ---- the left edge, seen obliquely: an upright panel, sheared ----
        Item {
            id: side
            objectName: "playerSide"
            y: root.topSpace
            width: root.sideW
            height: root.h
            transform: Matrix4x4 {
                matrix: Qt.matrix4x4(1, 0, 0, 0,
                                     root.k, 1, 0, -root.k * root.sideW,
                                     0, 0, 1, 0,
                                     0, 0, 0, 1)
            }

            Rectangle {
                anchors.fill: parent
                radius: 2
                border.color: Theme.mdPlayerWindowRimDark
                border.width: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.mdPlayerSide }
                    GradientStop { position: 0.78; color: Theme.mdPlayerSide }
                    GradientStop { position: 1.0; color: Theme.mdPlayerBezelLight }
                }
            }

            // Live glowing amber status LED above the OLED.
            Item {
                objectName: "sideStatusLed"
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.max(3, Math.round(root.h * 0.022))
                width: 10
                height: 10

                Rectangle {
                    visible: Playback.playing
                    anchors.centerIn: parent
                    width: 10
                    height: 10
                    radius: 5
                    color: Theme.mdPlayerLedGlow
                    opacity: 0.35
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 5
                    height: 5
                    radius: 2.5
                    color: Playback.playing ? Theme.mdPlayerLedCore
                         : Playback.paused ? Theme.accentMuted : Theme.miniLedOff
                    border.width: 1
                    border.color: Playback.playing ? Theme.mdPlayerLedGlow : Theme.mdLcdBorder
                }
            }

            MdSideLcd {
                id: lcdDisplay
                objectName: "sideLcd"
                x: Math.round(root.sideW * 0.14)
                y: Math.round(root.h * 0.08)
                width: root.sideW - 2 * x
                height: Math.round(root.h * 0.70)
                active: root.discVisible && Playback.hasTrack
                playing: Playback.playing
                animationsEnabled: root.animationsEnabled
                analyzerEnabled: Playback.analyzerEnabled
                levels: Playback.levels
                trackNumber: Playback.queue ? Playback.queue.currentIndex + 1 : 0
                positionMs: jog.scrubbing ? jog.scrubTargetMs : Playback.position
                durationMs: Playback.duration
                title: Playback.title
                displayMode: root.displayMode
            }

            // The jog barrel's side end with subtle amber accent stripe.
            Rectangle {
                x: Math.round(root.sideW * 0.18)
                y: Math.round(root.h * 0.835)
                width: root.sideW - 2 * x
                height: Math.round(root.h * 0.145)
                radius: 3
                color: Theme.mdPlayerBezel
                border.color: Theme.mdPlayerSeamMid
                border.width: 1

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.round(parent.height * 0.65)
                    width: Math.round(parent.width * 0.55)
                    height: 3
                    radius: 1.5
                    color: Theme.mdPlayerJogAccent
                }
            }
        }

        // ---- the face, straight on ----
        Rectangle {
            id: face
            objectName: "playerFace"
            x: root.sideW
            y: root.topSpace
            width: root.faceW
            height: root.h
            radius: Math.round(root.h * 0.035)
            border.color: Theme.mdPlayerEdgeDark
            border.width: 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.mdPlayerBodyTop }
                GradientStop { position: 0.45; color: Theme.mdPlayerBody }
                GradientStop { position: 1.0; color: Theme.mdPlayerBodyBottom }
            }

            // Machined top/right rim highlight.
            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: face.radius - 1
                color: "transparent"
                border.color: Theme.mdPlayerEdgeLight
                border.width: 1
                opacity: 0.5
            }

            // Glossy piano-black control bezel.
            Rectangle {
                x: 1
                y: 1
                width: root.bezelW - 1
                height: parent.height - 2
                radius: face.radius - 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.mdPlayerBezelLight }
                    GradientStop { position: 0.35; color: Theme.mdPlayerBezel }
                    GradientStop { position: 0.85; color: Theme.mdPlayerBezel }
                    GradientStop { position: 1.0; color: Theme.mdPlayerBezelLight }
                }
            }

            // Mirror-chrome vertical seam rail flanked by dark shadow grooves.
            Rectangle {
                x: root.bezelW - 2
                y: 1
                width: 3
                height: parent.height - 2
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.mdPlayerSeamDark }
                    GradientStop { position: 0.35; color: Theme.mdPlayerSeam }
                    GradientStop { position: 0.7; color: Theme.mdPlayerSeamMid }
                    GradientStop { position: 1.0; color: Theme.mdPlayerSeamDark }
                }
            }

            // The recessed cartridge bay under the lid.
            Rectangle {
                objectName: "playerBay"
                x: root.bayX
                y: root.bayY
                width: root.bayW
                height: root.bayH
                radius: 4
                color: Theme.mdPlayerBay

                Rectangle { // the spindle's ring
                    anchors.centerIn: parent
                    width: Math.round(root.bayW * 0.36)
                    height: width
                    radius: width / 2
                    color: "transparent"
                    border.color: Theme.mdPlayerBayDetail
                    border.width: 2
                }
                Rectangle { // the laser sled's slot
                    x: Math.round(parent.width * 0.14)
                    y: Math.round(parent.height * 0.6)
                    width: Math.round(parent.width * 0.12)
                    height: Math.round(parent.height * 0.3)
                    radius: 2
                    color: Theme.mdPlayerBayDetail
                }
            }
            Item { // where a cartridge sits
                id: seat
                x: root.bayX + Math.round((root.bayW - root.cartW) / 2)
                y: root.bayY + Math.round((root.bayH - root.cartH) / 2)
                width: root.cartW
                height: root.cartH
            }
            MdCartridge {
                id: loaded
                objectName: "playerCartridge"
                x: seat.x
                y: seat.y
                width: seat.width
                height: seat.height
                visible: root.discVisible && root.disc !== null
                mix: root.disc !== null && root.disc.kind === "playlist"
                caseId: root.disc ? root.disc.id : 0
                title: root.disc ? root.disc.title : ""
                coverUrl: root.disc ? root.disc.coverUrl : ""
                discPlaying: root.discTurning
                discPaused: root.discPaused
                discShown: root.animationsEnabled
            }

            // Hinged brushed-magnesium lid with silver-beveled smoked-glass viewing window.
            Item {
                id: lidPanel
                objectName: "playerLid"
                x: root.bezelW + 1
                y: 1
                width: root.lidW - 2
                height: parent.height - 2
                transform: Scale {
                    origin.x: lidPanel.width
                    xScale: Math.max(0.001, 1 - 0.86 * root.lidOpen)
                }

                // Opaque brushed-magnesium perimeter frame (4 strips around the window aperture).
                Rectangle { // top frame bar
                    x: 0
                    y: 0
                    width: parent.width
                    height: root.winY
                    radius: face.radius - 1
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Theme.mdPlayerLidFrameTop }
                        GradientStop { position: 1.0; color: Theme.mdPlayerLidFrameMid }
                    }
                }
                Rectangle { // bottom frame bar
                    x: 0
                    y: root.winY + root.winH
                    width: parent.width
                    height: Math.max(0, parent.height - (root.winY + root.winH))
                    radius: face.radius - 1
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Theme.mdPlayerLidFrameMid }
                        GradientStop { position: 1.0; color: Theme.mdPlayerLidFrameBot }
                    }
                }
                Rectangle { // left frame bar (carries the printed key labels)
                    x: 0
                    y: root.winY - 2
                    width: root.winX
                    height: root.winH + 4
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Theme.mdPlayerLidFrameTop }
                        GradientStop { position: 0.45; color: Theme.mdPlayerLidFrameMid }
                        GradientStop { position: 1.0; color: Theme.mdPlayerLidFrameBot }
                    }
                }
                Rectangle { // right frame bar
                    x: root.winX + root.winW
                    y: root.winY - 2
                    width: Math.max(0, parent.width - (root.winX + root.winW))
                    height: root.winH + 4
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Theme.mdPlayerLidFrameTop }
                        GradientStop { position: 0.45; color: Theme.mdPlayerLidFrameMid }
                        GradientStop { position: 1.0; color: Theme.mdPlayerLidFrameBot }
                    }
                }

                // Subtle brushed-metal sheen across the lid frame.
                Rectangle {
                    anchors.fill: parent
                    radius: face.radius - 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 0.35; color: Theme.mdPlayerLidSheen }
                        GradientStop { position: 0.7; color: "transparent" }
                    }
                    opacity: 0.45
                }

                // Smoked-glass viewing window + diagonal glass reflection.
                Rectangle {
                    id: glassWindow
                    x: root.winX - 1
                    y: root.winY - 1
                    width: root.winW
                    height: root.winH
                    radius: 4
                    color: Theme.mdPlayerLidTint
                    border.color: Theme.mdPlayerWindowRimDark
                    border.width: 1
                    clip: true

                    Shape {
                        anchors.fill: parent
                        ShapePath {
                            strokeWidth: -1
                            fillColor: Theme.mdPlayerLidSheen
                            startX: 0
                            startY: 0
                            PathLine { x: glassWindow.width * 0.62; y: 0 }
                            PathLine { x: 0; y: glassWindow.height * 0.44 }
                            PathLine { x: 0; y: 0 }
                        }
                    }
                }

                // Machined silver bezel rim around the viewing window.
                Rectangle {
                    x: glassWindow.x - 1
                    y: glassWindow.y - 1
                    width: glassWindow.width + 2
                    height: glassWindow.height + 2
                    radius: 5
                    color: "transparent"
                    border.color: Theme.mdPlayerLidBorder
                    border.width: 1
                    opacity: 0.72
                }

                // Top-left MAXIDISC silkscreen badge on the lid header.
                Text {
                    x: glassWindow.x
                    y: Math.max(3, Math.round((glassWindow.y - height) / 2))
                    text: "MAXIDISC"
                    color: Theme.mdPlayerBrandInk
                    font.pixelSize: Math.max(7, Math.round(root.h * 0.041))
                    font.bold: true
                    font.letterSpacing: 1.6
                }

                // Bottom-right warm-amber technical silkscreen accent.
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: Math.max(6, Math.round(root.h * 0.04))
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Math.max(4, Math.round((parent.height - (glassWindow.y + glassWindow.height) - height) / 2))
                    text: "PCM / ATRAC DIGITAL"
                    color: Theme.mdPlayerAccentSilk
                    font.pixelSize: Math.max(6, Math.round(root.h * 0.031))
                    font.bold: true
                    font.letterSpacing: 0.9
                }

                // Outer edge rim + inner hinge rim seen as the lid opens.
                Rectangle {
                    anchors.fill: parent
                    radius: face.radius - 1
                    color: "transparent"
                    border.color: Theme.mdPlayerEdgeLight
                    border.width: 1
                    opacity: 0.42
                }
                Rectangle {
                    width: Math.max(2, Math.round(root.h * 0.03))
                    height: parent.height
                    color: Theme.mdPlayerMetalDark
                    opacity: root.lidOpen
                    visible: root.lidOpen > 0.01
                }
            }

            Printed { centerY: root.h * 0.095 + displayKey.height / 2; text: "DISPLAY" }
            Printed { centerY: root.h * 0.275 + volDown.height / 2; text: "−  VOL  +" }
            Printed { centerY: root.h * 0.54 + stopKey.height / 2; text: "STOP" }
            Printed { centerY: root.h * 0.675 + pauseKey.height / 2; text: "PAUSE" }

            RoundKey {
                id: displayKey
                objectName: "keyDisplay"
                y: Math.round(root.h * 0.095)
                glyph: "•"
                tip: qsTr("Display: elapsed, remaining, title")
                onActivated: root.displayMode = (root.displayMode + 1) % 3
            }
            RoundKey {
                id: volDown
                objectName: "keyVolDown"
                y: Math.round(root.h * 0.215)
                glyph: "−"
                tip: qsTr("Volume down (-)")
                onActivated: root.stepVolume(-0.05)
            }
            RoundKey {
                objectName: "keyVolUp"
                y: Math.round(root.h * 0.335)
                glyph: "+"
                tip: qsTr("Volume up (+)")
                onActivated: root.stepVolume(0.05)
            }
            SilverKey {
                id: stopKey
                objectName: "keyStop"
                y: Math.round(root.h * 0.54)
                glyph: "■"
                tip: qsTr("Stop")
                onActivated: Playback.stop()
            }
            SilverKey {
                id: pauseKey
                objectName: "keyPause"
                y: Math.round(root.h * 0.675)
                glyph: "❚❚"
                showLed: Playback.playing || Playback.paused
                ledColor: Playback.playing ? Theme.mdPlayerPlayLed : Theme.accentMuted
                tip: qsTr("Pause / Play (Space)")
                onActivated: root.playPauseRequested()
            }

            // Track Scrub / Shuttle Jog Barrel at bottom-left:
            // - Scroll wheel: seek ±5 s (up = forward, down = backward)
            // - Drag vertically: live shuttle scrub (commits seek on release)
            // - Click top / middle / bottom: previous / play-pause / next
            Item {
                id: jog
                objectName: "jogLever"
                x: -Math.round(root.h * 0.022)
                y: Math.round(root.h * 0.835)
                width: Math.max(24, Math.round(root.h * 0.155))
                height: Math.round(root.h * 0.165) + root.jogDrop

                property real wheelAccum: 0
                property bool scrubbing: false
                property real scrubStartY: 0
                property real scrubStartMs: 0
                property real scrubTargetMs: 0
                property int knurlStep: 0

                Rectangle {
                    anchors.fill: parent
                    radius: Math.round(width * 0.28)
                    border.color: jog.scrubbing || jogMouse.containsMouse ? Theme.mdPlayerJogAccent : Theme.mdPlayerSeamMid
                    border.width: 1.5
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: jogMouse.containsMouse ? Theme.mdPlayerKeyHighlight : Theme.mdPlayerBezelLight }
                        GradientStop { position: 0.5; color: Theme.mdPlayerBezel }
                        GradientStop { position: 1.0; color: Theme.mdPlayerEdgeDark }
                    }
                }

                // Precision knurling ridges (subtly shift as you scrub/scroll).
                Repeater {
                    model: 5
                    Rectangle {
                        required property int index
                        readonly property real shift: ((jog.knurlStep % 3) + 3) % 3 - 1
                        x: Math.round(jog.width * 0.19)
                        width: Math.round(jog.width * 0.62)
                        y: Math.round(jog.height * (0.16 + index * 0.145) + shift)
                        height: 1.5
                        color: jog.scrubbing ? Theme.mdPlayerPlayLed : Theme.mdPlayerSeamMid
                        opacity: jog.scrubbing ? 0.9 : 0.72
                    }
                }

                // Warm amber shuttle accent notch at bottom of barrel.
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    width: Math.round(jog.width * 0.34)
                    height: 2.5
                    radius: 1
                    color: jog.scrubbing || jogMouse.containsMouse ? Theme.mdPlayerLedCore : Theme.mdPlayerJogAccent
                }

                MouseArea {
                    id: jogMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: jog.scrubbing ? Qt.SizeVerCursor : Qt.PointingHandCursor
                    preventStealing: true
                    onPressed: (mouse) => {
                        root.interacted();
                        jog.scrubbing = false;
                        jog.scrubStartY = mouse.y;
                        jog.scrubStartMs = Playback.position;
                        jog.scrubTargetMs = Playback.position;
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed || !Playback.hasTrack || !Playback.seekable || Playback.duration <= 0)
                            return;
                        const dy = jog.scrubStartY - mouse.y;
                        if (!jog.scrubbing && Math.abs(dy) >= 6)
                            jog.scrubbing = true;
                        if (jog.scrubbing) {
                            jog.scrubTargetMs = Math.max(0, Math.min(Playback.duration, jog.scrubStartMs + dy * 500));
                            jog.knurlStep = Math.round(dy / 4);
                        }
                    }
                    onReleased: (mouse) => {
                        if (jog.scrubbing) {
                            const target = Math.round(jog.scrubTargetMs);
                            jog.scrubbing = false;
                            Playback.seek(target);
                            return;
                        }
                        const third = mouse.y / jog.height;
                        if (third < 1 / 3)
                            Playback.previous();
                        else if (third > 2 / 3)
                            Playback.next();
                        else
                            root.playPauseRequested();
                    }
                    onCanceled: jog.scrubbing = false
                    onWheel: (wheel) => {
                        jog.wheelAccum += wheel.angleDelta.y;
                        if (jog.wheelAccum >= 120) {
                            jog.wheelAccum = 0;
                            jog.knurlStep += 1;
                            root.scrubBy(5000);
                        } else if (jog.wheelAccum <= -120) {
                            jog.wheelAccum = 0;
                            jog.knurlStep -= 1;
                            root.scrubBy(-5000);
                        }
                    }
                }

                ToolTip.visible: jogMouse.containsMouse
                ToolTip.delay: 600
                ToolTip.text: qsTr("Shuttle jog: scroll or drag to seek (±5 s); click top prev, mid play/pause, bottom next")
            }
        }

        // Top silver OPEN slide: eject.
        Rectangle {
            id: openSlide
            objectName: "openSlide"
            x: root.sideW + Math.round(root.h * 0.045) + Math.round(root.h * 0.04 * Math.min(1, root.lidOpen * 2))
            y: root.topSpace - root.tabH
            width: Math.round(root.h * 0.145)
            height: root.tabH + 2
            radius: 2
            border.color: Theme.mdPlayerMetalDark
            border.width: 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.mdPlayerMetalLight }
                GradientStop { position: 0.6; color: Theme.mdPlayerMetalMid }
                GradientStop { position: 1.0; color: Theme.mdPlayerMetalDark }
            }

            Row { // grip ridges
                anchors.centerIn: parent
                spacing: Math.max(2, Math.round(root.h * 0.012))
                Repeater {
                    model: 3
                    Rectangle {
                        width: 1
                        height: Math.max(2, Math.round(openSlide.height * 0.6))
                        color: Theme.mdPlayerMetalDark
                    }
                }
            }
            Item { // a hit target of at least 22 px
                anchors.centerIn: parent
                width: Math.max(22, parent.width)
                height: Math.max(22, parent.height)

                HoverHandler {
                    id: slideHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: {
                        root.interacted();
                        root.ejectRequested();
                    }
                }
            }
            ToolTip.visible: slideHover.hovered
            ToolTip.delay: 600
            ToolTip.text: qsTr("Open: eject (O)")
        }
    }
}
