// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Left pane of the Library and Export screens (docs/ui-draft): a dropdown picks what to
// browse (artists, genres, albums, playlists) and the list below drives the right side.
// Keyboard: moveSelection() moves the cursor and selects after a short pause, so holding
// j/k doesn't reload the right side for every row; commit() selects right away.
// Artists and genres have an "All" row at index -1.
Pane {
    id: root

    enum Mode { Artists, Genres, Albums, Playlists }

    property int mode: BrowsePane.Artists
    property string filterText
    property bool paneActive: false
    property bool showPlaylistTools: true
    // Library / Export: the selection follows the cursor (after a short pause) and a new mode
    // selects its current row. False (the MD Visualizer): `selected` only comes from commit(),
    // i.e. a click, Enter or l.
    property bool autoSelect: true
    // False: only the dropdown shows (the MD Visualizer puts its pile of cases below it).
    property bool listsShown: true
    // The dropdown and the rule under it: the pane's height when the lists aren't shown.
    // (From sizes, not positions: those depend on the pane's height, which this sets.)
    readonly property real headerHeight: modeBox.implicitHeight + 2 * Theme.spaceSM + 1

    readonly property bool filtered: filterText.trim() !== ""
    readonly property ListView currentList: [artistList, genreList, albumList, playlistList][mode]
    readonly property bool hasAllRow: !filtered && (mode === BrowsePane.Artists || mode === BrowsePane.Genres)
    // The cursor is on the first row ("All", if there is one): "up" would leave the list.
    readonly property bool atTop: currentList.count === 0 || currentList.currentIndex <= (hasAllRow ? -1 : 0)

    // `entry` is the row's roles (LibraryListModel.get), or null for the "All" row.
    signal selected(int mode, var entry)
    // The user clicked in this pane (the window gives it keyboard focus).
    signal interacted()
    // A row (not "All") was double-clicked; it's the current row now (Export adds it).
    signal rowDoubleClicked()

    // The row under the cursor as {kind, id, name} (a device sync entry: kind is "artist",
    // "genre", "album" or "playlist"), or null on an "All" row or an empty list.
    function currentItem(): var {
        const i = currentList.currentIndex;
        if (i < 0)
            return null;
        const e = [artistModel, genreModel, albumModel, playlistModel][mode].get(i);
        switch (mode) {
        case BrowsePane.Artists:
            return { kind: "artist", id: e.artistId, name: e.name };
        case BrowsePane.Genres:
            return { kind: "genre", id: e.genreId, name: e.name };
        case BrowsePane.Albums:
            return { kind: "album", id: e.albumId, name: e.artist ? e.title + " – " + e.artist : e.title };
        default:
            return { kind: "playlist", id: e.playlistId, name: e.name };
        }
    }

    function moveSelection(delta: int) {
        const list = currentList;
        if (list.count === 0)
            return;
        const i = Math.max(hasAllRow ? -1 : 0, Math.min(list.count - 1, list.currentIndex + delta));
        if (i === list.currentIndex)
            return;
        list.currentIndex = i;
        if (i >= 0)
            list.positionViewAtIndex(i, ListView.Contain);
        else
            list.positionViewAtBeginning();
        if (autoSelect)
            commitTimer.restart();
    }

    // The album under the cursor in Albums mode, else 0.
    function currentAlbumId(): int {
        const i = albumList.currentIndex;
        return mode === BrowsePane.Albums && i >= 0 ? albumModel.get(i).albumId : 0;
    }

    function commit() {
        commitTimer.stop();
        const i = currentList.currentIndex;
        if (i < 0) {
            if (hasAllRow)
                root.selected(mode, null);
            return;
        }
        const models = [artistModel, genreModel, albumModel, playlistModel];
        root.selected(mode, models[mode].get(i));
    }

    function setMode(m: int) {
        if (m === mode)
            return;
        mode = m;
        modeBox.currentIndex = m;
        if (autoSelect)
            commit();
    }

    // Right-click menus (Q1; the library's browse pane, not Export's yet). The row with a menu
    // open is outlined; it isn't selected (what's on the right stays).
    property bool contextMenus: false
    property int contextTarget: -1
    // Another screen's own entries for a row: function(kind, id, name, index) → entries (the
    // Export screen: "Add to <device>" first). None: the library's.
    property var entriesFor: null

    function contextEntries(index: int): var {
        const list = currentList;
        if (index < 0 || index >= list.count)
            return []; // "All artists" / "All genres": not the whole library from one click
        const r = list.model.get(index);
        if (entriesFor) {
            const item = [{ kind: "artist", id: r.artistId, name: r.name }, { kind: "genre", id: r.genreId, name: r.name },
                          { kind: "album", id: r.albumId, name: r.artist ? r.title + " – " + r.artist : r.title },
                          { kind: "playlist", id: r.playlistId, name: r.name }][mode];
            return entriesFor(item.kind, item.id, item.name, index);
        }
        switch (mode) {
        case BrowsePane.Artists:
            return ContextMenus.itemEntries("artist", r.artistId, r.name);
        case BrowsePane.Genres:
            return ContextMenus.itemEntries("genre", r.genreId, r.name);
        case BrowsePane.Albums:
            return ContextMenus.albumEntries(r.albumId, r.title);
        case BrowsePane.Playlists:
            return ContextMenus.playlistEntries(r.playlistId, r.name, r.availableCount);
        }
        return [];
    }

    function openContextMenu(index: int, item: Item, x: real, y: real) {
        if (!contextMenus)
            return;
        const entries = contextEntries(index);
        if (entries.length === 0)
            return;
        contextTarget = index;
        ContextMenus.open(item, x, y, entries, () => { root.contextTarget = -1; });
    }

    // `,` / Menu: the cursor's row.
    function openContextMenuForCurrent() {
        const list = currentList;
        const item = list.currentItem;
        if (item)
            openContextMenu(list.currentIndex, item, Math.min(item.width * 0.35, 220), item.height);
    }

    function clickRow(list: ListView, index: int) {
        list.currentIndex = index;
        root.interacted();
        commit();
    }

    function syncCursorAfterLoad(list: ListView, supportsAll: bool) {
        if (root.filtered) {
            list.currentIndex = list.count > 0 ? 0 : -1;
            if (list.count > 0)
                list.positionViewAtBeginning();
        } else if (supportsAll) {
            if (list.currentIndex >= list.count)
                list.currentIndex = -1;
        } else if (list.currentIndex >= list.count) {
            list.currentIndex = list.count > 0 ? 0 : -1;
        }
        if (root.autoSelect && list === root.currentList && (root.filtered || supportsAll))
            commit();
    }

    onFilteredChanged: {
        if (!filtered) {
            if (mode === BrowsePane.Artists)
                artistList.currentIndex = -1;
            else if (mode === BrowsePane.Genres)
                genreList.currentIndex = -1;
            if (autoSelect)
                commit();
        }
    }

    padding: 0
    background: Rectangle {
        color: Theme.surface
    }

    ArtistListModel {
        id: artistModel
        filterText: root.filterText
        onLoadingChanged: if (!loading) root.syncCursorAfterLoad(artistList, true)
    }
    GenreListModel {
        id: genreModel
        filterText: root.filterText
        onLoadingChanged: if (!loading) root.syncCursorAfterLoad(genreList, true)
    }
    AlbumListModel {
        id: albumModel
        filterText: root.filterText
        onLoadingChanged: if (!loading) root.syncCursorAfterLoad(albumList, false)
    }
    PlaylistListModel {
        id: playlistModel
        filterText: root.filterText
        onLoadingChanged: if (!loading) root.syncCursorAfterLoad(playlistList, false)
    }

    Component {
        id: allArtistsHeader
        NavRow {
            width: artistList.width
            text: qsTr("All artists")
            font.bold: true
            current: artistList.currentIndex === -1
            paneActive: root.paneActive
            onClicked: root.clickRow(artistList, -1)
        }
    }

    Component {
        id: allGenresHeader
        NavRow {
            width: genreList.width
            text: qsTr("All genres")
            font.bold: true
            current: genreList.currentIndex === -1
            paneActive: root.paneActive
            onClicked: root.clickRow(genreList, -1)
        }
    }

    Timer {
        id: commitTimer
        interval: 80
        onTriggered: root.commit()
    }

    FileDialog {
        id: importDialog
        title: qsTr("Import playlists")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Playlists (*.m3u *.m3u8)")]
        onAccepted: {
            const id = Library.importPlaylists(selectedFiles);
            if (id > 0) {
                // The last one imported, named like Library names it: the file's base name.
                const file = decodeURIComponent(selectedFiles[selectedFiles.length - 1].toString().split("/").pop());
                root.selected(BrowsePane.Playlists, { playlistId: id, name: file.replace(/\.m3u8?$/i, ""), itemCount: -1 });
            }
        }
    }

    FocusBar {
        active: root.paneActive
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ComboBox {
            id: modeBox
            objectName: "browseModeBox"
            Layout.fillWidth: true
            Layout.margins: Theme.spaceSM
            model: [qsTr("Artists"), qsTr("Genres"), qsTr("Albums"), qsTr("Playlists")]
            currentIndex: root.mode
            onActivated: (index) => {
                root.interacted();
                root.setMode(index);
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spaceSM
            Layout.rightMargin: Theme.spaceSM
            visible: root.showPlaylistTools && root.listsShown && root.mode === BrowsePane.Playlists

            Button {
                Layout.fillWidth: true
                text: qsTr("Import .m3u…")
                flat: true
                focusPolicy: Qt.NoFocus
                onClicked: importDialog.open()
            }
        }

        Rectangle {
            id: rule
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.border
        }

        Item { // keeps the dropdown at the top while the lists are hidden
            Layout.fillHeight: true
            visible: !root.listsShown
        }

        StackLayout {
            id: lists
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.listsShown
            currentIndex: root.mode

            ListView {
                id: artistList
                objectName: "artistList"
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                model: artistModel
                ScrollBar.vertical: ScrollBar {}

                header: root.filtered ? null : allArtistsHeader

                Label {
                    anchors.centerIn: parent
                    visible: root.filtered && !artistModel.loading && artistList.count === 0
                    width: parent.width - 24
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("No artists match “%1”.").arg(root.filterText.trim())
                    color: Theme.textMuted
                }

                delegate: NavRow {
                    id: artistRow
                    required property int index
                    required property int artistId
                    required property string name
                    required property int albumCount

                    width: artistList.width
                    current: ListView.isCurrentItem
                    paneActive: root.paneActive
                    onClicked: root.clickRow(artistList, index)
                    onDoubleClicked: {
                        root.clickRow(artistList, index);
                        root.rowDoubleClicked();
                    }
                    menuTarget: root.contextTarget === index && root.currentList === artistList
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: point => root.openContextMenu(artistRow.index, artistRow, point.position.x, point.position.y)
                    }

                    contentItem: RowLayout {
                        Label {
                            Layout.fillWidth: true
                            text: artistRow.name
                            elide: Text.ElideRight
                        }
                        Label {
                            text: artistRow.albumCount
                            color: Theme.textMuted
                        }
                    }
                }
            }

            ListView {
                id: genreList
                objectName: "genreList"
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                model: genreModel
                ScrollBar.vertical: ScrollBar {}

                header: root.filtered ? null : allGenresHeader

                Label {
                    anchors.centerIn: parent
                    visible: root.filtered && !genreModel.loading && genreList.count === 0
                    width: parent.width - 24
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("No genres match “%1”.").arg(root.filterText.trim())
                    color: Theme.textMuted
                }

                delegate: NavRow {
                    id: genreRow
                    required property int index
                    required property int genreId
                    required property string name
                    required property int albumCount

                    width: genreList.width
                    current: ListView.isCurrentItem
                    paneActive: root.paneActive
                    onClicked: root.clickRow(genreList, index)
                    onDoubleClicked: {
                        root.clickRow(genreList, index);
                        root.rowDoubleClicked();
                    }
                    menuTarget: root.contextTarget === index && root.currentList === genreList
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: point => root.openContextMenu(genreRow.index, genreRow, point.position.x, point.position.y)
                    }

                    contentItem: RowLayout {
                        Label {
                            Layout.fillWidth: true
                            text: genreRow.name
                            elide: Text.ElideRight
                        }
                        Label {
                            text: genreRow.albumCount
                            color: Theme.textMuted
                        }
                    }
                }
            }

            ListView {
                id: albumList
                objectName: "albumList"
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                model: albumModel
                ScrollBar.vertical: ScrollBar {}

                Label {
                    anchors.centerIn: parent
                    visible: root.filtered && !albumModel.loading && albumList.count === 0
                    width: parent.width - 24
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("No albums match “%1”.").arg(root.filterText.trim())
                    color: Theme.textMuted
                }

                delegate: NavRow {
                    id: albumRow
                    required property int index
                    required property int albumId
                    required property string title
                    required property string artist

                    width: albumList.width
                    current: ListView.isCurrentItem
                    paneActive: root.paneActive
                    onClicked: root.clickRow(albumList, index)
                    onDoubleClicked: {
                        root.clickRow(albumList, index);
                        root.rowDoubleClicked();
                    }
                    menuTarget: root.contextTarget === index && root.currentList === albumList
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: point => root.openContextMenu(albumRow.index, albumRow, point.position.x, point.position.y)
                    }

                    contentItem: ColumnLayout {
                        spacing: 0
                        Label {
                            Layout.fillWidth: true
                            text: albumRow.title
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: albumRow.artist
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontSmall
                            color: Theme.textMuted
                        }
                    }
                }
            }

            ListView {
                id: playlistList
                objectName: "playlistList"
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                model: playlistModel
                ScrollBar.vertical: ScrollBar {}

                delegate: NavRow {
                    id: playlistRow
                    required property int index
                    required property int playlistId
                    required property string name
                    required property int availableCount

                    width: playlistList.width
                    current: ListView.isCurrentItem
                    paneActive: root.paneActive
                    onClicked: root.clickRow(playlistList, index)
                    onDoubleClicked: {
                        root.clickRow(playlistList, index);
                        root.rowDoubleClicked();
                    }
                    menuTarget: root.contextTarget === index && root.currentList === playlistList
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: point => root.openContextMenu(playlistRow.index, playlistRow, point.position.x, point.position.y)
                    }

                    contentItem: RowLayout {
                        Label {
                            Layout.fillWidth: true
                            text: playlistRow.name
                            elide: Text.ElideRight
                        }
                        Label {
                            text: playlistRow.availableCount
                            color: Theme.textMuted
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: playlistList.count === 0 && !playlistModel.loading
                    width: parent.width - 24
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: root.filtered
                          ? qsTr("No playlists match “%1”.").arg(root.filterText.trim())
                          : qsTr("No playlists yet. Save the queue as one, or import an .m3u file.")
                    color: Theme.textMuted
                }
            }
        }
    }
}
