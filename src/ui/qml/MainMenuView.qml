// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// Main menu (2×2 grid): 1 Music Library, 2 Export, 3 MD Visualizer, 4 MD Labels.
Item {
    id: root

    property bool active: false // this screen has keyboard focus
    property int currentTile: 0
    readonly property int enabledTiles: 4

    signal tileActivated(int index)

    // Keyboard: h/j/k/l within the 2×2 grid, Enter opens. Returns false for "move right" from
    // the right column (tiles 1 or 3) so Main can move focus to the queue, if open.
    function handleAction(action: int): bool {
        switch (action) {
        case KeyRouter.MoveLeft:
            if (currentTile % 2 === 1)
                --currentTile;
            return true;
        case KeyRouter.MoveRight:
            if (currentTile % 2 === 1)
                return false;
            ++currentTile;
            return true;
        case KeyRouter.MoveUp:
            if (currentTile >= 2)
                currentTile -= 2;
            return true;
        case KeyRouter.MoveDown:
            if (currentTile + 2 < enabledTiles)
                currentTile += 2;
            return true;
        case KeyRouter.Activate:
            tileActivated(currentTile);
            return true;
        }
        return false;
    }

    function back(): bool {
        return false;
    }

    readonly property int outerPad: Math.min(Theme.space2XL, Math.max(Theme.spaceSM, Math.round(Math.min(width, height) * 0.05)))
    readonly property int gridGap: width < 560 || height < 380 ? Theme.spaceSM : Theme.spaceLG

    GridLayout {
        id: tileGrid
        objectName: "mainMenuGrid"
        anchors.centerIn: parent
        columns: 2
        rowSpacing: root.gridGap
        columnSpacing: root.gridGap
        width: Math.max(0, Math.min(parent.width - 2 * root.outerPad, 820))
        height: Math.max(0, Math.min(parent.height - 2 * root.outerPad, 520))

        MenuTile {
            objectName: "libraryTile"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            Layout.preferredWidth: 1
            Layout.preferredHeight: 1
            number: 1
            label: qsTr("Music Library")
            iconKind: "library"
            subtitle: Library.folders.length === 0 ? qsTr("Add a music folder to begin")
                    : qsTr("%1 albums · %2 tracks").arg(Library.albumCount).arg(Library.trackCount)
            current: root.currentTile === 0
            paneActive: root.active
            onActivated: {
                root.currentTile = 0;
                root.tileActivated(0);
            }
        }
        MenuTile {
            objectName: "exportTile"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            Layout.preferredWidth: 1
            Layout.preferredHeight: 1
            number: 2
            label: qsTr("Export")
            iconKind: "export"
            subtitle: qsTr("USB · DAP · MiniDisc")
            current: root.currentTile === 1
            paneActive: root.active
            onActivated: {
                root.currentTile = 1;
                root.tileActivated(1);
            }
        }
        MenuTile {
            objectName: "visualizerTile"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            Layout.preferredWidth: 1
            Layout.preferredHeight: 1
            number: 3
            label: qsTr("MD Visualizer")
            iconKind: "visualizer"
            subtitle: qsTr("Pick a MiniDisc from the pile")
            current: root.currentTile === 2
            paneActive: root.active
            onActivated: {
                root.currentTile = 2;
                root.tileActivated(2);
            }
        }
        MenuTile {
            objectName: "labelsTile"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            Layout.preferredWidth: 1
            Layout.preferredHeight: 1
            number: 4
            label: qsTr("MD Labels")
            iconKind: "labels"
            subtitle: Labels.batch.count > 0 ? Labels.slotSummary : qsTr("Print disc & slipcase sheets")
            current: root.currentTile === 3
            paneActive: root.active
            onActivated: {
                root.currentTile = 3;
                root.tileActivated(3);
            }
        }
    }
}
