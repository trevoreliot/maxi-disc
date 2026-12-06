// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One numbered main-menu tile: number, illustration, label, subtitle.
// `current` = keyboard cursor; `interactive: false` greys it out (tooltip still works).
Rectangle {
    id: root

    property int number: 1
    property string label
    property string subtitle
    property string iconKind: "library"
    property bool current: false
    property bool paneActive: false
    property bool interactive: true
    property string toolTip

    signal activated()

    readonly property bool compact: height < 220 || width < 260
    readonly property bool tight: height < 150 || width < 190
    readonly property int innerMargin: tight ? Theme.spaceSM : compact ? Theme.spaceMD : Theme.spaceXL
    readonly property int innerSpacing: tight ? Theme.spaceXS : compact ? Theme.spaceSM : Theme.spaceMD
    readonly property bool showSubtitle: height >= 108 && subtitle !== ""
    readonly property bool showIcon: height >= 92 && width >= 120

    radius: Theme.radiusLarge
    clip: true
    color: hover.hovered && interactive ? Theme.surfaceElevated : Theme.surface
    border.width: current && paneActive ? 2 : 1
    border.color: current && paneActive ? Theme.focusRing : current ? Theme.accentMuted : Theme.border
    opacity: interactive ? 1.0 : 0.5

    HoverHandler {
        id: hover
        cursorShape: root.interactive ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
    TapHandler {
        enabled: root.interactive
        onTapped: root.activated()
    }
    ToolTip.visible: hover.hovered && toolTip !== ""
    ToolTip.text: toolTip
    ToolTip.delay: 500

    Label {
        id: numberLabel
        objectName: "tileNumberLabel"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.innerMargin
        anchors.leftMargin: root.innerMargin
        text: root.number
        font.pixelSize: root.tight ? Theme.fontHeading : root.compact ? Theme.fontTitle : Theme.fontDisplay
        font.family: Theme.fontMono
        color: root.current && root.paneActive ? Theme.focusRing : Theme.textMuted
    }

    ColumnLayout {
        id: tileContent
        objectName: "tileContent"
        anchors.fill: parent
        anchors.margins: root.innerMargin
        spacing: root.innerSpacing

        Item {
            visible: !root.showIcon
            Layout.fillHeight: true
        }
        MenuIcon {
            objectName: "tileIcon"
            visible: root.showIcon
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            Layout.leftMargin: root.width < 220 ? numberLabel.implicitWidth + Theme.spaceSM : 0
            Layout.rightMargin: root.width < 220 ? numberLabel.implicitWidth + Theme.spaceSM : 0
            kind: root.iconKind
            muted: !root.interactive
        }
        Label {
            objectName: "tileTitleLabel"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: root.label
            font.pixelSize: root.tight ? Theme.fontBody : root.compact ? Theme.fontHeading : Theme.fontTitle
            font.bold: true
            color: Theme.textPrimary
            elide: Text.ElideRight
        }
        Label {
            objectName: "tileSubtitleLabel"
            visible: root.showSubtitle
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: root.subtitle
            font.pixelSize: Theme.fontSmall
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
        Item {
            visible: !root.showIcon
            Layout.fillHeight: true
        }
    }
}
