// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Screen 4, MD Labels (L2): pick albums from the Library (default) or a chosen music folder
// (<root>/<artist>/<album>), manage an 8-album (Letter) or 9-album (A4) sticker-sheet batch,
// preview the rendered PDF pages (with optional cut/bleed/safe guides and calibration test sheet),
// and print at true 100% scale via shell `lp`.
//
// Keyboard: left column stacks Source (Library or Folder) over Batch; j/k move between them at
// their edges. i / Enter in Source adds an album (Enter on a folder artist expands/collapses it).
// In Batch: x / Delete removes, X clears, J / K move an album down/up. l moves into the Preview
// pane (h/l flip pages, S prints), h returns to the left column. Esc leaves test-sheet preview
// first, then backs out to the main menu.
Item {
    id: root

    enum Pane { Source, Batch, Preview }
    enum SourceTab { LibrarySource, FolderSource }

    property string searchText
    property bool active: false
    property int focusedPane: LabelsView.Source
    property int leftPane: LabelsView.Source
    property int sourceTab: LabelsView.LibrarySource
    property bool zoomFull: false
    property bool stylePanelOpen: false

    onSearchTextChanged: {
        Labels.libraryModel.filterText = searchText;
        Labels.folderModel.filterText = searchText;
    }

    readonly property int pane: focusedPane === LabelsView.Batch && Labels.batch.count === 0
                                ? LabelsView.Source : focusedPane
    readonly property alias libraryList: libraryListView
    readonly property alias folderList: folderListView
    readonly property alias batchList: batchListView

    signal interacted()
    signal findArtRequested(int albumId)

    // Enter (`activate`): expand/collapse an artist row, or add an album row.
    // `i` (`addArtistToo = true`): also lets you add every album of a highlighted artist at once.
    function activateCurrentSourceItem(addArtistToo: bool) {
        if (sourceTab === LabelsView.LibrarySource) {
            const idx = Labels.libraryModel.currentIndex;
            const row = Labels.libraryModel.get(idx);
            if (!row || row.name === undefined)
                return;
            if (row.isArtist) {
                if (addArtistToo)
                    Labels.addLibraryItem("artist", row.artistId);
                else
                    Labels.toggleLibraryArtist(idx);
            } else {
                Labels.addLibraryAlbum(row.albumId);
            }
            return;
        }
        const idx = Labels.folderModel.currentIndex;
        const row = Labels.folderModel.get(idx);
        if (!row || row.name === undefined)
            return;
        if (row.isArtist)
            Labels.toggleFolderArtist(idx);
        else
            Labels.addFolderAlbum(row.folderPath, row.artist, row.name);
    }

    function openFolderPicker() {
        sourceTab = LabelsView.FolderSource;
        folderDialog.open();
    }

    function back(): bool {
        if (Labels.testSheetMode) {
            Labels.exitTestSheet();
            return true;
        }
        if (stylePanelOpen) {
            stylePanelOpen = false;
            return true;
        }
        if (zoomFull) {
            zoomFull = false;
            return true;
        }
        return false;
    }

    function moveLibrarySelection(delta: int) {
        const n = Labels.libraryModel.count;
        if (n === 0)
            return;
        const next = Math.max(0, Math.min(n - 1, Labels.libraryModel.currentIndex + delta));
        Labels.libraryModel.currentIndex = next;
        libraryListView.positionViewAtIndex(next, ListView.Contain);
    }

    function moveFolderSelection(delta: int) {
        const n = Labels.folderModel.count;
        if (n === 0)
            return;
        const next = Math.max(0, Math.min(n - 1, Labels.folderModel.currentIndex + delta));
        Labels.folderModel.currentIndex = next;
        folderListView.positionViewAtIndex(next, ListView.Contain);
    }

    function moveBatchSelection(delta: int) {
        const n = Labels.batch.count;
        if (n === 0)
            return;
        const next = Math.max(0, Math.min(n - 1, Labels.batch.currentIndex + delta));
        Labels.batch.currentIndex = next;
        batchListView.positionViewAtIndex(next, ListView.Contain);
    }

    function handleAction(action: int): bool {
        if (action === KeyRouter.ExportSync) { // S = print current sheet
            Labels.printCurrent();
            return true;
        }
        if (action === KeyRouter.ClearQueue) { // X = clear batch
            Labels.clearBatch();
            return true;
        }

        if (pane === LabelsView.Preview) {
            switch (action) {
            case KeyRouter.MoveLeft:
                if (Labels.currentPage > 0) {
                    Labels.currentPage = Labels.currentPage - 1;
                } else {
                    focusedPane = (leftPane === LabelsView.Batch && Labels.batch.count > 0)
                                  ? LabelsView.Batch : LabelsView.Source;
                }
                return true;
            case KeyRouter.MoveRight:
                if (Labels.currentPage + 1 < Labels.pageCount) {
                    Labels.currentPage = Labels.currentPage + 1;
                    return true;
                }
                return false; // hand off to open queue
            case KeyRouter.MoveDown:
                if (Labels.currentPage + 1 < Labels.pageCount)
                    Labels.currentPage = Labels.currentPage + 1;
                return true;
            case KeyRouter.MoveUp:
                if (Labels.currentPage > 0)
                    Labels.currentPage = Labels.currentPage - 1;
                return true;
            case KeyRouter.Activate:
                zoomFull = !zoomFull;
                return true;
            }
            return false;
        }

        if (pane === LabelsView.Source) {
            switch (action) {
            case KeyRouter.MoveDown:
                if (sourceTab === LabelsView.LibrarySource) {
                    if (Labels.libraryModel.count > 0 && Labels.libraryModel.currentIndex >= Labels.libraryModel.count - 1
                            && Labels.batch.count > 0) {
                        focusedPane = LabelsView.Batch;
                        Labels.batch.currentIndex = 0;
                    } else {
                        moveLibrarySelection(1);
                    }
                } else {
                    if (Labels.folderModel.count > 0 && Labels.folderModel.currentIndex >= Labels.folderModel.count - 1
                            && Labels.batch.count > 0) {
                        focusedPane = LabelsView.Batch;
                        Labels.batch.currentIndex = 0;
                    } else {
                        moveFolderSelection(1);
                    }
                }
                return true;
            case KeyRouter.MoveUp:
                if (sourceTab === LabelsView.LibrarySource)
                    moveLibrarySelection(-1);
                else
                    moveFolderSelection(-1);
                return true;
            case KeyRouter.MoveLeft:
                return true;
            case KeyRouter.MoveRight:
                leftPane = LabelsView.Source;
                focusedPane = LabelsView.Preview;
                return true;
            case KeyRouter.Activate:
                activateCurrentSourceItem(false);
                return true;
            case KeyRouter.AddToDevice:
                activateCurrentSourceItem(true);
                return true;
            case KeyRouter.ToggleOnDevice: // o toggles Library <-> Folder source
                sourceTab = sourceTab === LabelsView.LibrarySource ? LabelsView.FolderSource : LabelsView.LibrarySource;
                return true;
            }
            return false;
        }

        // Batch pane
        switch (action) {
        case KeyRouter.MoveDown:
            moveBatchSelection(1);
            return true;
        case KeyRouter.MoveUp:
            if (Labels.batch.currentIndex <= 0)
                focusedPane = LabelsView.Source;
            else
                moveBatchSelection(-1);
            return true;
        case KeyRouter.MoveLeft:
            return true;
        case KeyRouter.MoveRight:
            leftPane = LabelsView.Batch;
            focusedPane = LabelsView.Preview;
            return true;
        case KeyRouter.ExportRemove:
        case KeyRouter.DeleteMdTracks:
            if (Labels.batch.currentIndex >= 0)
                Labels.removeAt(Labels.batch.currentIndex);
            return true;
        case KeyRouter.MoveMdTrackDown:
            if (Labels.batch.currentIndex >= 0 && Labels.batch.currentIndex + 1 < Labels.batch.count)
                Labels.moveItem(Labels.batch.currentIndex, Labels.batch.currentIndex + 1);
            return true;
        case KeyRouter.MoveMdTrackUp:
            if (Labels.batch.currentIndex > 0)
                Labels.moveItem(Labels.batch.currentIndex, Labels.batch.currentIndex - 1);
            return true;
        }
        return false;
    }

    component SmallTab: Button {
        property bool selected: false
        flat: !selected
        highlighted: selected
        focusPolicy: Qt.NoFocus
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose music folder for MD Labels")
        currentFolder: Labels.folderRoot !== "" ? ("file://" + Labels.folderRoot) : ""
        onAccepted: Labels.setFolderRootUrl(selectedFolder)
    }

    FileDialog {
        id: savePdfDialog
        title: qsTr("Save label sheet PDF")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pdf"
        nameFilters: [qsTr("PDF files (*.pdf)")]
        onAccepted: Labels.savePdfAs(selectedFile)
    }

    SplitView {
        anchors.fill: parent
        orientation: Qt.Horizontal

        // --- Left column: Album source (Library / Folder) stacked above the Batch list ---
        ColumnLayout {
            SplitView.preferredWidth: 330
            SplitView.minimumWidth: 260
            SplitView.maximumWidth: 480
            spacing: 0

            // Top: Album Source
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: 360

                FocusBar {
                    active: root.active && root.pane === LabelsView.Source
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    // Source switcher header
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: Theme.spaceSM
                        spacing: Theme.spaceXS

                        SmallTab {
                            objectName: "labelsLibraryTab"
                            selected: root.sourceTab === LabelsView.LibrarySource
                            text: qsTr("Library")
                            onClicked: {
                                root.sourceTab = LabelsView.LibrarySource;
                                root.focusedPane = LabelsView.Source;
                                root.interacted();
                            }
                        }
                        SmallTab {
                            objectName: "labelsFolderTab"
                            selected: root.sourceTab === LabelsView.FolderSource
                            text: qsTr("Folder")
                            onClicked: {
                                root.sourceTab = LabelsView.FolderSource;
                                root.focusedPane = LabelsView.Source;
                                root.interacted();
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Button {
                            objectName: "chooseLabelFolderButton"
                            text: qsTr("Pick folder…")
                            flat: true
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                root.interacted();
                                root.openFolderPicker();
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: Theme.border
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        currentIndex: root.sourceTab

                        // Tab 0: Music Library expandable Artist -> Album tree
                        ColumnLayout {
                            spacing: Theme.spaceXS

                            TextField {
                                id: libraryFilter
                                objectName: "libraryFilterField"
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.spaceSM
                                Layout.rightMargin: Theme.spaceSM
                                Layout.topMargin: Theme.spaceXS
                                placeholderText: qsTr("Filter artists and albums…")
                                text: Labels.libraryModel.filterText
                                onTextChanged: Labels.libraryModel.filterText = text
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width - 2 * Theme.spaceMD
                                    visible: Labels.libraryModel.count === 0
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    color: Theme.textMuted
                                    text: Labels.libraryModel.filterText !== ""
                                          ? qsTr("No library artists or albums match “%1”.").arg(Labels.libraryModel.filterText)
                                          : qsTr("No albums in your music library yet. Add a folder in the main menu or use Pick folder…")
                                }

                                ListView {
                                    id: libraryListView
                                    objectName: "labelsLibraryList"
                                    anchors.fill: parent
                                    visible: Labels.libraryModel.count > 0
                                    clip: true
                                    model: Labels.libraryModel
                                    currentIndex: Labels.libraryModel.currentIndex
                                    ScrollBar.vertical: ScrollBar {}

                                    delegate: NavRow {
                                        id: libRow
                                        required property int index
                                        required property bool isArtist
                                        required property string name
                                        required property string artist
                                        required property int artistId
                                        required property int albumId
                                        required property int year
                                        required property int trackCount
                                        required property bool hasArt
                                        required property int albumCount
                                        required property bool expanded

                                        width: libraryListView.width
                                        current: index === Labels.libraryModel.currentIndex
                                        paneActive: root.active && root.pane === LabelsView.Source
                                                    && root.sourceTab === LabelsView.LibrarySource
                                        leftPadding: isArtist ? Theme.spaceSM : Theme.spaceLG
                                        rightPadding: Theme.spaceSM
                                        topPadding: Theme.spaceXS
                                        bottomPadding: Theme.spaceXS

                                        onClicked: {
                                            Labels.libraryModel.currentIndex = index;
                                            root.focusedPane = LabelsView.Source;
                                            root.interacted();
                                            if (isArtist)
                                                Labels.toggleLibraryArtist(index);
                                        }
                                        onDoubleClicked: {
                                            Labels.libraryModel.currentIndex = index;
                                            if (!isArtist)
                                                Labels.addLibraryAlbum(albumId);
                                        }

                                        contentItem: RowLayout {
                                            spacing: Theme.spaceXS
                                            Label {
                                                visible: libRow.isArtist
                                                text: libRow.expanded ? "▾" : "▸"
                                                color: Theme.textMuted
                                            }
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 0
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: libRow.name
                                                    font.bold: libRow.isArtist
                                                    color: libRow.isArtist ? Theme.textPrimary : Theme.textSecondary
                                                    elide: Text.ElideRight
                                                }
                                                Label {
                                                    visible: !libRow.isArtist
                                                    Layout.fillWidth: true
                                                    text: (libRow.year > 0 ? String(libRow.year) + " · " : "")
                                                          + qsTr("%1 tracks").arg(libRow.trackCount)
                                                          + (!libRow.hasArt ? " · " + qsTr("no art") : "")
                                                    font.pixelSize: Theme.fontMicro
                                                    color: Theme.textMuted
                                                    elide: Text.ElideRight
                                                }
                                            }
                                            Label {
                                                visible: libRow.isArtist
                                                text: String(libRow.albumCount)
                                                font.pixelSize: Theme.fontMicro
                                                color: Theme.textMuted
                                            }
                                            ToolButton {
                                                objectName: "addLibraryAlbumButton"
                                                visible: !libRow.isArtist
                                                text: "+"
                                                focusPolicy: Qt.NoFocus
                                                onClicked: Labels.addLibraryAlbum(libRow.albumId)
                                                ToolTip.visible: hovered
                                                ToolTip.text: qsTr("Add to label sheet")
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Tab 1: Disk Folder Picker (<root>/<artist>/<album>)
                        ColumnLayout {
                            spacing: Theme.spaceXS

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.spaceSM
                                Layout.rightMargin: Theme.spaceSM
                                Layout.topMargin: Theme.spaceXS
                                spacing: Theme.spaceXS
                                visible: Labels.folderRoot !== ""

                                Label {
                                    objectName: "folderRootLabel"
                                    Layout.fillWidth: true
                                    text: Labels.folderRoot
                                    font.pixelSize: Theme.fontMicro
                                    font.family: Theme.fontMono
                                    color: Theme.textMuted
                                    elide: Text.ElideMiddle
                                }
                                BusyIndicator {
                                    Layout.preferredWidth: 16
                                    Layout.preferredHeight: 16
                                    running: Labels.scanningFolder
                                    visible: running
                                }
                            }

                            TextField {
                                id: folderFilter
                                objectName: "folderFilterField"
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.spaceSM
                                Layout.rightMargin: Theme.spaceSM
                                visible: Labels.folderRoot !== ""
                                placeholderText: qsTr("Filter artists and albums…")
                                text: Labels.folderModel.filterText
                                onTextChanged: Labels.folderModel.filterText = text
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                // Empty state when no folder chosen yet
                                ColumnLayout {
                                    anchors.centerIn: parent
                                    width: parent.width - 2 * Theme.spaceMD
                                    visible: Labels.folderRoot === ""
                                    spacing: Theme.spaceSM

                                    Label {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.Wrap
                                        color: Theme.textSecondary
                                        text: qsTr("Pick a folder laid out as <artist>/<album> to select albums directly from disk.")
                                    }
                                    Button {
                                        objectName: "emptyChooseFolderButton"
                                        Layout.alignment: Qt.AlignHCenter
                                        highlighted: true
                                        text: qsTr("Choose music folder…")
                                        focusPolicy: Qt.NoFocus
                                        onClicked: root.openFolderPicker()
                                    }
                                }

                                // Empty scan state
                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width - 2 * Theme.spaceMD
                                    visible: Labels.folderRoot !== "" && !Labels.scanningFolder && Labels.folderModel.count === 0
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    color: Theme.textMuted
                                    text: Labels.folderModel.filterText !== ""
                                          ? qsTr("No folders match “%1”.").arg(Labels.folderModel.filterText)
                                          : qsTr("No <artist>/<album> audio folders found here.")
                                }

                                ListView {
                                    id: folderListView
                                    objectName: "labelsFolderList"
                                    anchors.fill: parent
                                    visible: Labels.folderModel.count > 0
                                    clip: true
                                    model: Labels.folderModel
                                    currentIndex: Labels.folderModel.currentIndex
                                    ScrollBar.vertical: ScrollBar {}

                                    delegate: NavRow {
                                        id: folderRow
                                        required property int index
                                        required property bool isArtist
                                        required property string name
                                        required property string artist
                                        required property string folderPath
                                        required property int albumCount
                                        required property bool expanded

                                        width: folderListView.width
                                        current: index === Labels.folderModel.currentIndex
                                        paneActive: root.active && root.pane === LabelsView.Source
                                                    && root.sourceTab === LabelsView.FolderSource
                                        leftPadding: isArtist ? Theme.spaceSM : Theme.spaceLG
                                        rightPadding: Theme.spaceSM
                                        topPadding: Theme.spaceXS
                                        bottomPadding: Theme.spaceXS

                                        onClicked: {
                                            Labels.folderModel.currentIndex = index;
                                            root.focusedPane = LabelsView.Source;
                                            root.interacted();
                                            if (isArtist)
                                                Labels.toggleFolderArtist(index);
                                        }
                                        onDoubleClicked: {
                                            Labels.folderModel.currentIndex = index;
                                            if (!isArtist)
                                                Labels.addFolderAlbum(folderPath, artist, name);
                                        }

                                        contentItem: RowLayout {
                                            spacing: Theme.spaceXS
                                            Label {
                                                visible: folderRow.isArtist
                                                text: folderRow.expanded ? "▾" : "▸"
                                                color: Theme.textMuted
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                text: folderRow.name
                                                font.bold: folderRow.isArtist
                                                color: folderRow.isArtist ? Theme.textPrimary : Theme.textSecondary
                                                elide: Text.ElideRight
                                            }
                                            Label {
                                                visible: folderRow.isArtist
                                                text: String(folderRow.albumCount)
                                                font.pixelSize: Theme.fontMicro
                                                color: Theme.textMuted
                                            }
                                            ToolButton {
                                                objectName: "addFolderAlbumButton"
                                                visible: !folderRow.isArtist
                                                text: "+"
                                                focusPolicy: Qt.NoFocus
                                                onClicked: Labels.addFolderAlbum(folderRow.folderPath, folderRow.artist, folderRow.name)
                                                ToolTip.visible: hovered
                                                ToolTip.text: qsTr("Add to label sheet")
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Action bar under Source list
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: Theme.spaceXS
                        Layout.leftMargin: Theme.spaceSM
                        Layout.rightMargin: Theme.spaceSM
                        spacing: Theme.spaceXS

                        Label {
                            Layout.fillWidth: true
                            font.pixelSize: Theme.fontMicro
                            color: Theme.textMuted
                            elide: Text.ElideRight
                            text: qsTr("Double-click or press i / Enter to add")
                        }
                        Button {
                            objectName: "addSourceToBatchButton"
                            text: qsTr("Add (i)")
                            flat: true
                            focusPolicy: Qt.NoFocus
                            onClicked: root.activateCurrentSourceItem(true)
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
            }

            // Bottom: Label Sheet Batch
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 230
                Layout.minimumHeight: 150

                FocusBar {
                    active: root.active && root.pane === LabelsView.Batch
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: Theme.spaceSM
                        spacing: Theme.spaceXS

                        Label {
                            objectName: "batchSummaryLabel"
                            Layout.fillWidth: true
                            text: Labels.slotSummary
                            font.bold: true
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        Button {
                            objectName: "clearBatchButton"
                            visible: Labels.batch.count > 0
                            text: qsTr("Clear (X)")
                            flat: true
                            focusPolicy: Qt.NoFocus
                            onClicked: Labels.clearBatch()
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Label {
                            anchors.centerIn: parent
                            width: parent.width - 2 * Theme.spaceMD
                            visible: Labels.batch.count === 0
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textMuted
                            text: qsTr("No albums queued yet. 2 pages hold %1 albums on %2.")
                                      .arg(Labels.capacity).arg(Labels.paperName)
                        }

                        ListView {
                            id: batchListView
                            objectName: "labelsBatchList"
                            anchors.fill: parent
                            visible: Labels.batch.count > 0
                            clip: true
                            model: Labels.batch
                            currentIndex: Labels.batch.currentIndex
                            ScrollBar.vertical: ScrollBar {}

                            delegate: NavRow {
                                id: batchRow
                                required property int index
                                required property string title
                                required property string artist
                                required property int trackCount
                                required property int artPx
                                required property bool hasArt
                                required property bool lowResArt
                                required property var warnings
                                required property int albumId
                                required property bool hasCustomStyle

                                width: batchListView.width
                                current: index === Labels.batch.currentIndex
                                paneActive: root.active && root.pane === LabelsView.Batch
                                leftPadding: Theme.spaceSM
                                rightPadding: Theme.spaceXS
                                topPadding: Theme.spaceXS
                                bottomPadding: Theme.spaceXS

                                onClicked: {
                                    Labels.batch.currentIndex = index;
                                    root.focusedPane = LabelsView.Batch;
                                    root.interacted();
                                }
                                onDoubleClicked: {
                                    Labels.batch.currentIndex = index;
                                    root.stylePanelOpen = true;
                                }

                                contentItem: RowLayout {
                                    spacing: Theme.spaceXS
                                    Label {
                                        text: String(batchRow.index + 1)
                                        font.family: Theme.fontMono
                                        font.pixelSize: Theme.fontSmall
                                        color: Theme.textMuted
                                        Layout.preferredWidth: 18
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Label {
                                            Layout.fillWidth: true
                                            text: batchRow.title
                                            font.bold: true
                                            elide: Text.ElideRight
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: (batchRow.artist !== "" ? batchRow.artist + " · " : "")
                                                  + qsTr("%1 tracks").arg(batchRow.trackCount)
                                                  + " · "
                                                  + (!batchRow.hasArt ? qsTr("no art")
                                                     : batchRow.lowResArt ? qsTr("%1 px (low-res)").arg(batchRow.artPx)
                                                                          : qsTr("%1 px").arg(batchRow.artPx))
                                                  + (batchRow.hasCustomStyle ? " · " + qsTr("styled") : "")
                                            font.pixelSize: Theme.fontMicro
                                            color: (!batchRow.hasArt || batchRow.lowResArt) ? Theme.errorText : Theme.textMuted
                                            elide: Text.ElideRight
                                        }
                                    }
                                    ToolButton {
                                        text: "⚙"
                                        focusPolicy: Qt.NoFocus
                                        onClicked: {
                                            const same = Labels.batch.currentIndex === batchRow.index;
                                            Labels.batch.currentIndex = batchRow.index;
                                            root.stylePanelOpen = same ? !root.stylePanelOpen : true;
                                        }
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Style & crop this album")
                                    }
                                    ToolButton {
                                        text: "✕"
                                        focusPolicy: Qt.NoFocus
                                        onClicked: Labels.removeAt(batchRow.index)
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Remove (x)")
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // --- Right column: PDF Sheet Preview + Bottom Print Bar ---
        ColumnLayout {
            SplitView.fillWidth: true
            spacing: 0

            // Preview toolbar
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 44

                FocusBar {
                    active: root.active && root.pane === LabelsView.Preview
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spaceMD
                    anchors.rightMargin: Theme.spaceMD
                    spacing: Theme.spaceSM

                    Label {
                        objectName: "previewTitleLabel"
                        text: Labels.testSheetMode ? qsTr("Calibration Test Sheet") : qsTr("PDF Sheet Preview")
                        font.pixelSize: Theme.fontHeading
                        font.bold: true
                    }

                    // Page navigation
                    RowLayout {
                        visible: Labels.pageCount > 0
                        spacing: 2

                        ToolButton {
                            objectName: "prevPageButton"
                            text: "‹"
                            enabled: Labels.currentPage > 0
                            focusPolicy: Qt.NoFocus
                            onClicked: Labels.currentPage = Labels.currentPage - 1
                        }
                        Label {
                            objectName: "pageIndicatorLabel"
                            text: qsTr("Page %1 / %2").arg(Labels.currentPage + 1).arg(Labels.pageCount)
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textSecondary
                        }
                        ToolButton {
                            objectName: "nextPageButton"
                            text: "›"
                            enabled: Labels.currentPage + 1 < Labels.pageCount
                            focusPolicy: Qt.NoFocus
                            onClicked: Labels.currentPage = Labels.currentPage + 1
                        }
                    }

                    Item { Layout.fillWidth: true }

                    ComboBox {
                        id: layoutModeBox
                        objectName: "layoutModeComboBox"
                        model: [qsTr("Straight-edge"), qsTr("Compact")]
                        currentIndex: Labels.layoutMode
                        focusPolicy: Qt.NoFocus
                        onActivated: index => Labels.layoutMode = index
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Straight-edge: 4 albums/page aligned for a 12\" paper cutter · Compact: maximum sheet density")
                    }

                    CheckBox {
                        objectName: "showGuidesCheck"
                        text: qsTr("Guides")
                        checked: Labels.showGuides
                        enabled: !Labels.testSheetMode
                        focusPolicy: Qt.NoFocus
                        onToggled: Labels.showGuides = checked
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Overlay cut (black), bleed (cyan), and safe (magenta) guides")
                    }

                    Button {
                        objectName: "stylePanelToggle"
                        visible: Labels.hasSelectedAlbum && !Labels.testSheetMode
                        text: qsTr("Style")
                        checkable: true
                        checked: root.stylePanelOpen
                        highlighted: checked
                        flat: !checked
                        focusPolicy: Qt.NoFocus
                        onClicked: root.stylePanelOpen = !root.stylePanelOpen
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Tweak crop, spine text, layout, fonts, and colours for the selected album")
                    }

                    Button {
                        objectName: "zoomToggleButton"
                        visible: Labels.pageCount > 0
                        text: root.zoomFull ? qsTr("Fit") : qsTr("100%")
                        flat: true
                        focusPolicy: Qt.NoFocus
                        onClicked: root.zoomFull = !root.zoomFull
                    }

                    Button {
                        objectName: "testSheetButton"
                        text: Labels.testSheetMode ? qsTr("Exit test sheet") : qsTr("Test sheet")
                        highlighted: Labels.testSheetMode
                        flat: !Labels.testSheetMode
                        focusPolicy: Qt.NoFocus
                        onClicked: {
                            if (Labels.testSheetMode)
                                Labels.exitTestSheet();
                            else
                                Labels.previewTestSheet();
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Preview and print a placeholder sheet with a 100 mm calibration ruler")
                    }

                    Button {
                        objectName: "savePdfButton"
                        text: qsTr("Save PDF…")
                        flat: true
                        enabled: Labels.pageCount > 0 && !Labels.rendering
                        focusPolicy: Qt.NoFocus
                        onClicked: savePdfDialog.open()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
            }

            // Main PDF page preview canvas + optional L3 inline per-album Style & Crop drawer
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

            Rectangle {
                id: previewCanvas
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.surfaceInset
                clip: true

                TapHandler {
                    onTapped: {
                        root.focusedPane = LabelsView.Preview;
                        root.interacted();
                    }
                }

                // Empty preview prompt
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 2 * Theme.spaceXL, 460)
                    visible: Labels.pageCount === 0 && !Labels.rendering
                    spacing: Theme.spaceMD

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        font.pixelSize: Theme.fontHeading
                        color: Theme.textSecondary
                        text: qsTr("No label sheet preview yet")
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        color: Theme.textMuted
                        text: qsTr("Add albums from the Library or a music folder on the left (up to %1 albums fit on 2 %2 pages), or generate a calibration test sheet to verify your printer's 100 mm scale.")
                                  .arg(Labels.capacity).arg(Labels.paperName)
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: Theme.spaceSM
                        Button {
                            text: qsTr("Pick music folder…")
                            focusPolicy: Qt.NoFocus
                            onClicked: root.openFolderPicker()
                        }
                        Button {
                            text: qsTr("Preview test sheet")
                            highlighted: true
                            focusPolicy: Qt.NoFocus
                            onClicked: Labels.previewTestSheet()
                        }
                    }
                }

                Flickable {
                    id: previewFlick
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMD
                    visible: Labels.pageCount > 0
                    clip: true
                    contentWidth: Math.max(width, sheetFrame.width)
                    contentHeight: Math.max(height, sheetFrame.height)
                    ScrollBar.horizontal: ScrollBar { policy: root.zoomFull ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                    ScrollBar.vertical: ScrollBar { policy: root.zoomFull ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

                    Rectangle {
                        id: sheetFrame
                        readonly property real aspect: previewImg.sourceSize.height > 0
                                                       ? previewImg.sourceSize.width / previewImg.sourceSize.height
                                                       : (215.9 / 279.4)
                        readonly property real fitH: Math.max(120, previewFlick.height - 8)
                        readonly property real fitW: Math.max(100, previewFlick.width - 8)
                        readonly property real scaledW: Math.min(fitW, fitH * aspect)
                        readonly property real scaledH: scaledW / aspect

                        width: root.zoomFull && previewImg.sourceSize.width > 0 ? previewImg.sourceSize.width : scaledW
                        height: root.zoomFull && previewImg.sourceSize.height > 0 ? previewImg.sourceSize.height : scaledH
                        x: Math.max(0, (previewFlick.contentWidth - width) / 2)
                        y: Math.max(0, (previewFlick.contentHeight - height) / 2)
                        color: "white"
                        border.color: Theme.borderStrong
                        border.width: 1

                        Image {
                            id: previewImg
                            objectName: "labelPreviewImage"
                            anchors.fill: parent
                            anchors.margins: 1
                            cache: false
                            smooth: true
                            fillMode: Image.PreserveAspectFit
                            source: Labels.currentPageUrl
                        }
                    }
                }

                BusyIndicator {
                    anchors.centerIn: parent
                    running: Labels.rendering
                    visible: running
                }
            }

            // L3: Inline per-album style & crop drawer
            Rectangle {
                id: styleDrawer
                objectName: "labelStyleDrawer"
                Layout.preferredWidth: 290
                Layout.fillHeight: true
                visible: root.stylePanelOpen && Labels.hasSelectedAlbum && !Labels.testSheetMode
                color: Theme.surface

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    color: Theme.border
                }

                ScrollView {
                    anchors.fill: parent
                    anchors.leftMargin: 1
                    contentWidth: availableWidth
                    clip: true

                    ColumnLayout {
                        width: styleDrawer.width - 2 * Theme.spaceSM - 1
                        x: Theme.spaceSM
                        y: Theme.spaceSM
                        spacing: Theme.spaceSM

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceXS
                            Label {
                                Layout.fillWidth: true
                                text: Labels.selectedAlbumLabel
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Button {
                                objectName: "resetStyleButton"
                                text: qsTr("Reset auto")
                                flat: true
                                enabled: Labels.selectedHasCustomStyle
                                focusPolicy: Qt.NoFocus
                                onClicked: Labels.resetSelectedStyle()
                            }
                        }

                        Button {
                            objectName: "labelFindArtButton"
                            Layout.fillWidth: true
                            visible: Labels.selectedAlbumId > 0
                            highlighted: Labels.selectedNeedsArt
                            text: Labels.selectedNeedsArt ? qsTr("Find higher-res cover… (a)") : qsTr("Find cover… (a)")
                            focusPolicy: Qt.NoFocus
                            onClicked: root.findArtRequested(Labels.selectedAlbumId)
                        }

                        Label {
                            text: qsTr("Custom spine text")
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textSecondary
                        }
                        TextField {
                            id: spineField
                            objectName: "spineTextField"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Auto: Artist · Album")
                            text: Labels.selectedSpineText
                            onTextEdited: Labels.selectedSpineText = text
                        }

                        Label {
                            text: qsTr("Slipcase front layout")
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textSecondary
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Repeater {
                                model: [qsTr("Fit left"), qsTr("Fit right"), qsTr("Fill")]
                                delegate: Button {
                                    required property int index
                                    required property string modelData
                                    objectName: index === 0 ? "frontFitLeftButton"
                                              : index === 1 ? "frontFitRightButton" : "frontFillButton"
                                    Layout.fillWidth: true
                                    text: modelData
                                    checkable: true
                                    checked: Labels.selectedFrontLayout === index
                                    highlighted: checked
                                    focusPolicy: Qt.NoFocus
                                    onClicked: Labels.selectedFrontLayout = index
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Disc crop (horizontal)")
                                font.pixelSize: Theme.fontSmall
                                color: Theme.textSecondary
                            }
                            Label {
                                text: Math.round(Labels.selectedDiscFocus * 100) + "%"
                                font.pixelSize: Theme.fontMicro
                                font.family: Theme.fontMono
                                color: Theme.textMuted
                            }
                        }
                        Slider {
                            objectName: "discFocusSlider"
                            Layout.fillWidth: true
                            from: 0.0
                            to: 1.0
                            stepSize: 0.05
                            value: Labels.selectedDiscFocus
                            focusPolicy: Qt.NoFocus
                            onMoved: Labels.selectedDiscFocus = value
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            opacity: Labels.selectedFrontLayout === 2 ? 1.0 : 0.45
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Front crop (vertical, Fill)")
                                font.pixelSize: Theme.fontSmall
                                color: Theme.textSecondary
                            }
                            Label {
                                text: Math.round(Labels.selectedFrontFocus * 100) + "%"
                                font.pixelSize: Theme.fontMicro
                                font.family: Theme.fontMono
                                color: Theme.textMuted
                            }
                        }
                        Slider {
                            objectName: "frontFocusSlider"
                            Layout.fillWidth: true
                            enabled: Labels.selectedFrontLayout === 2
                            from: 0.0
                            to: 1.0
                            stepSize: 0.05
                            value: Labels.selectedFrontFocus
                            focusPolicy: Qt.NoFocus
                            onMoved: Labels.selectedFrontFocus = value
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: Theme.spaceSM
                            rowSpacing: Theme.spaceXS

                            Label { text: qsTr("Columns"); font.pixelSize: Theme.fontSmall; color: Theme.textSecondary }
                            ComboBox {
                                objectName: "columnsComboBox"
                                Layout.fillWidth: true
                                model: [qsTr("Auto"), "1", "2", "3"]
                                currentIndex: Labels.selectedColumns
                                focusPolicy: Qt.NoFocus
                                onActivated: index => Labels.selectedColumns = index
                            }

                            Label { text: qsTr("Numbers"); font.pixelSize: Theme.fontSmall; color: Theme.textSecondary }
                            ComboBox {
                                objectName: "numberingComboBox"
                                Layout.fillWidth: true
                                model: ["01", "1.", qsTr("None")]
                                currentIndex: Labels.selectedNumbering
                                focusPolicy: Qt.NoFocus
                                onActivated: index => Labels.selectedNumbering = index
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceMD
                            CheckBox {
                                objectName: "durationsCheck"
                                text: qsTr("Durations")
                                checked: Labels.selectedDurations
                                focusPolicy: Qt.NoFocus
                                onToggled: Labels.selectedDurations = checked
                            }
                            CheckBox {
                                objectName: "uppercaseCheck"
                                text: qsTr("Uppercase")
                                checked: Labels.selectedUppercase
                                focusPolicy: Qt.NoFocus
                                onToggled: Labels.selectedUppercase = checked
                            }
                        }

                        Label { text: qsTr("Fonts"); font.pixelSize: Theme.fontSmall; color: Theme.textSecondary }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: Theme.spaceXS
                            rowSpacing: Theme.spaceXS

                            Label { text: qsTr("Spine"); font.pixelSize: Theme.fontMicro; color: Theme.textMuted }
                            ComboBox {
                                objectName: "spineFontCombo"
                                Layout.fillWidth: true
                                model: Labels.availableFonts
                                currentIndex: {
                                    for (let i = 0; i < Labels.availableFonts.length; ++i)
                                        if (Labels.availableFonts[i] === Labels.selectedSpineFont) return i;
                                    return 0;
                                }
                                focusPolicy: Qt.NoFocus
                                onActivated: index => Labels.selectedSpineFont = Labels.availableFonts[index]
                            }

                            Label { text: qsTr("Title"); font.pixelSize: Theme.fontMicro; color: Theme.textMuted }
                            ComboBox {
                                objectName: "titleFontCombo"
                                Layout.fillWidth: true
                                model: Labels.availableFonts
                                currentIndex: {
                                    for (let i = 0; i < Labels.availableFonts.length; ++i)
                                        if (Labels.availableFonts[i] === Labels.selectedTitleFont) return i;
                                    return 0;
                                }
                                focusPolicy: Qt.NoFocus
                                onActivated: index => Labels.selectedTitleFont = Labels.availableFonts[index]
                            }

                            Label { text: qsTr("Tracks"); font.pixelSize: Theme.fontMicro; color: Theme.textMuted }
                            ComboBox {
                                objectName: "textFontCombo"
                                Layout.fillWidth: true
                                model: Labels.availableFonts
                                currentIndex: {
                                    for (let i = 0; i < Labels.availableFonts.length; ++i)
                                        if (Labels.availableFonts[i] === Labels.selectedTextFont) return i;
                                    return 0;
                                }
                                focusPolicy: Qt.NoFocus
                                onActivated: index => Labels.selectedTextFont = Labels.availableFonts[index]
                            }
                        }

                        Label { text: qsTr("Colours (#rrggbb)"); font.pixelSize: Theme.fontSmall; color: Theme.textSecondary }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: 3
                            columnSpacing: Theme.spaceXS
                            rowSpacing: Theme.spaceXS

                            Label { text: qsTr("Bg"); font.pixelSize: Theme.fontMicro; color: Theme.textMuted }
                            Rectangle {
                                implicitWidth: 18; implicitHeight: 18; radius: Theme.radiusSmall
                                color: Labels.selectedBg !== "" ? Labels.selectedBg : Theme.surfaceInset
                                border.color: Theme.borderStrong
                            }
                            TextField {
                                objectName: "bgColorField"
                                Layout.fillWidth: true
                                font.family: Theme.fontMono
                                text: Labels.selectedBg
                                onTextEdited: Labels.selectedBg = text
                            }

                            Label { text: qsTr("Text"); font.pixelSize: Theme.fontMicro; color: Theme.textMuted }
                            Rectangle {
                                implicitWidth: 18; implicitHeight: 18; radius: Theme.radiusSmall
                                color: Labels.selectedFg !== "" ? Labels.selectedFg : Theme.surfaceInset
                                border.color: Theme.borderStrong
                            }
                            TextField {
                                objectName: "fgColorField"
                                Layout.fillWidth: true
                                font.family: Theme.fontMono
                                text: Labels.selectedFg
                                onTextEdited: Labels.selectedFg = text
                            }

                            Label { text: qsTr("Accent"); font.pixelSize: Theme.fontMicro; color: Theme.textMuted }
                            Rectangle {
                                implicitWidth: 18; implicitHeight: 18; radius: Theme.radiusSmall
                                color: Labels.selectedAccent !== "" ? Labels.selectedAccent : Theme.surfaceInset
                                border.color: Theme.borderStrong
                            }
                            TextField {
                                objectName: "accentColorField"
                                Layout.fillWidth: true
                                font.family: Theme.fontMono
                                text: Labels.selectedAccent
                                onTextEdited: Labels.selectedAccent = text
                            }
                        }

                        Item { Layout.preferredHeight: Theme.spaceSM }
                    }
                }
            }
            }

            // Warnings strip (low-res art, squeezed spine, shortened tracks)
            Pane {
                Layout.fillWidth: true
                visible: Labels.warnings.length > 0 && !Labels.testSheetMode
                padding: Theme.spaceXS
                background: Rectangle {
                    color: Theme.infoBg
                }
                Label {
                    objectName: "labelWarningsLabel"
                    width: parent.width
                    font.pixelSize: Theme.fontSmall
                    color: Theme.infoText
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: qsTr("Warnings (%1): %2").arg(Labels.warnings.length).arg(Labels.warnings.join(" · "))
                }
            }

            // Error strip
            Pane {
                Layout.fillWidth: true
                visible: Labels.errorString !== ""
                padding: Theme.spaceXS
                background: Rectangle {
                    color: Theme.errorBg
                }
                RowLayout {
                    width: parent.width
                    Label {
                        objectName: "labelErrorLabel"
                        Layout.fillWidth: true
                        text: Labels.errorString
                        font.pixelSize: Theme.fontSmall
                        color: Theme.errorText
                        wrapMode: Text.Wrap
                    }
                    ToolButton {
                        text: "✕"
                        focusPolicy: Qt.NoFocus
                        onClicked: Labels.clearError()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
            }

            // --- Bottom Print Bar (exact shell `lp` controls) ---
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: printBarLayout.implicitHeight + 2 * Theme.spaceSM
                color: Theme.surface

                ColumnLayout {
                    id: printBarLayout
                    anchors.fill: parent
                    anchors.margins: Theme.spaceSM
                    spacing: Theme.spaceXS

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSM

                        Label {
                            text: qsTr("Paper:")
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textSecondary
                        }
                        ComboBox {
                            id: paperBox
                            objectName: "paperComboBox"
                            model: [qsTr("US Letter (8)"), Labels.layoutMode === 0 ? qsTr("A4 (8)") : qsTr("A4 (9)")]
                            currentIndex: Labels.paper
                            focusPolicy: Qt.NoFocus
                            onActivated: index => Labels.paper = index
                        }

                        Label {
                            text: qsTr("Printer:")
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textSecondary
                        }
                        ComboBox {
                            id: printerBox
                            objectName: "printerComboBox"
                            Layout.minimumWidth: 160
                            Layout.maximumWidth: 240
                            model: {
                                const defLabel = Labels.defaultPrinter !== ""
                                    ? qsTr("Default (%1)").arg(Labels.defaultPrinter)
                                    : qsTr("System default");
                                return [defLabel].concat(Labels.printers);
                            }
                            currentIndex: {
                                if (Labels.selectedPrinter === "")
                                    return 0;
                                for (let i = 0; i < Labels.printers.length; ++i) {
                                    if (Labels.printers[i] === Labels.selectedPrinter)
                                        return i + 1;
                                }
                                return 0;
                            }
                            focusPolicy: Qt.NoFocus
                            onActivated: index => {
                                Labels.selectedPrinter = index === 0 ? "" : Labels.printers[index - 1];
                            }
                        }
                        ToolButton {
                            objectName: "refreshPrintersButton"
                            text: "↻"
                            focusPolicy: Qt.NoFocus
                            onClicked: Labels.refreshPrinters()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Refresh CUPS printers")
                        }

                        CheckBox {
                            objectName: "grayscaleCheck"
                            text: qsTr("Grayscale proof")
                            checked: Labels.grayscale
                            focusPolicy: Qt.NoFocus
                            onToggled: Labels.grayscale = checked
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Print in monochrome for cheap plain-paper proofs before using sticker paper")
                        }

                        Label {
                            text: qsTr("Copies:")
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textSecondary
                        }
                        SpinBox {
                            objectName: "copiesSpinBox"
                            from: 1
                            to: 20
                            value: Labels.copies
                            focusPolicy: Qt.NoFocus
                            onValueModified: Labels.copies = value
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            objectName: "printLabelsButton"
                            highlighted: Labels.pageCount > 0 && !Labels.rendering && !Labels.printing
                            enabled: Labels.pageCount > 0 && !Labels.rendering && !Labels.printing
                            text: Labels.printing ? qsTr("Printing…") : qsTr("Print (S)")
                            focusPolicy: Qt.NoFocus
                            onClicked: Labels.printCurrent()
                        }
                    }

                    // Exact shell `lp` command preview (confirms true-size flags)
                    Label {
                        objectName: "lpCommandLabel"
                        Layout.fillWidth: true
                        text: Labels.lpCommandPreview
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.fontMicro
                        color: Theme.textMuted
                        elide: Text.ElideMiddle
                    }
                }
            }
        }
    }
}
