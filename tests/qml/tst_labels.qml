// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import MusicMdManager

// Screen 4 (L2): 2×2 MainMenuView tile, Library & Folder album selection, batch management,
// multi-page PDF sheet preview (with guides and test sheet), and true-size shell `lp` printing.
TestCase {
    id: tc
    name: "Labels"
    visible: true
    when: windowShown

    Component {
        id: mainComp
        Main {}
    }

    function cleanup() {
        Labels.exitTestSheet();
        Labels.clearBatch();
        Labels.showGuides = false;
        Labels.paper = 0; // Letter
        Labels.layoutMode = 0; // Straight-edge
        Labels.grayscale = false;
        Labels.copies = 1;
        Labels.selectedPrinter = "";
        Labels.libraryModel.filterText = "";
        Labels.folderModel.filterText = "";
        for (let i = Labels.libraryModel.count - 1; i >= 0; --i) {
            const row = Labels.libraryModel.get(i);
            if (row.isArtist && row.expanded)
                Labels.toggleLibraryArtist(i);
        }
        Labels.clearError();
        fakeLabelPrinter.clear();
    }

    function act(win, action, times) {
        for (let i = 0; i < (times === undefined ? 1 : times); ++i)
            win.handleAction(action);
    }

    function test_menuTileOpensLabels() {
        const win = createTemporaryObject(mainComp, tc);
        if (screenshotDir !== "") {
            wait(100);
            grabImage(win.contentItem.parent).save(screenshotDir + "/main-menu-2x2.png");
        }
        act(win, KeyRouter.MoveDown);
        act(win, KeyRouter.MoveRight);
        compare(win.mainMenu.currentTile, 3);
        act(win, KeyRouter.Activate);
        compare(win.currentScreen, Main.LabelsScreen);
        compare(win.chrome.title, "4  MD Labels");

        act(win, KeyRouter.Back);
        compare(win.currentScreen, Main.MenuScreen);

        const tile = findChild(win.mainMenu, "labelsTile");
        verify(tile !== null);
        mouseClick(tile);
        compare(win.currentScreen, Main.LabelsScreen);
    }

    function test_libraryPickPreviewAndPrint() {
        const win = createTemporaryObject(mainComp, tc);
        win.showScreen(Main.LabelsScreen);
        const lv = win.labelsView;

        // Wait for fake CUPS printers and library artist tree to load.
        tryVerify(() => Labels.printers.length === 2, 5000);
        compare(Labels.defaultPrinter, "Canon_G600");
        tryVerify(() => Labels.libraryModel.count >= 4, 5000);

        // Find Radiohead (has 2 albums: OK Computer and Kid A), expand it, and pick Kid A individually.
        let radioheadRow = -1;
        for (let i = 0; i < Labels.libraryModel.count; ++i) {
            if (Labels.libraryModel.get(i).name === "Radiohead") {
                radioheadRow = i;
                break;
            }
        }
        verify(radioheadRow >= 0);
        Labels.libraryModel.currentIndex = radioheadRow;
        compare(Labels.libraryModel.get(radioheadRow).isArtist, true);
        compare(Labels.libraryModel.get(radioheadRow).expanded, false);
        act(win, KeyRouter.Activate); // Enter expands artist -> reveals its albums
        compare(Labels.libraryModel.get(radioheadRow).expanded, true);
        compare(Labels.libraryModel.get(radioheadRow + 1).isArtist, false);
        compare(Labels.libraryModel.get(radioheadRow + 2).isArtist, false);

        // Move down to first album (OK Computer) and add it via `i`, then move to second (Kid A) and add via Enter.
        act(win, KeyRouter.MoveDown);
        act(win, KeyRouter.AddToDevice);
        tryCompare(Labels.batch, "count", 1, 5000);

        act(win, KeyRouter.MoveDown);
        act(win, KeyRouter.Activate);
        tryCompare(Labels.batch, "count", 2, 5000);

        // Wait for auto-render + preview image load.
        tryVerify(() => !Labels.rendering && Labels.pageCount >= 1 && Labels.previewRevision > 0, 10000);
        const previewImg = findChild(lv, "labelPreviewImage");
        verify(previewImg !== null);
        tryCompare(previewImg, "status", Image.Ready, 5000);

        // Toggle guides & verify re-render bumps revision.
        const revBefore = Labels.previewRevision;
        Labels.showGuides = true;
        tryVerify(() => !Labels.rendering && Labels.previewRevision > revBefore, 10000);

        if (screenshotDir !== "") {
            wait(100);
            grabImage(win.contentItem.parent).save(screenshotDir + "/labels-view.png");
        }

        // Switch paper to A4: Straight-edge (default) holds 8 slots, Compact holds 9 slots.
        compare(Labels.layoutMode, 0);
        Labels.paper = 1;
        compare(Labels.capacity, 8);
        tryVerify(() => !Labels.rendering, 10000);

        const revStraight = Labels.previewRevision;
        Labels.layoutMode = 1; // Compact
        compare(Labels.capacity, 9);
        tryVerify(() => !Labels.rendering && Labels.previewRevision > revStraight, 10000);

        Labels.layoutMode = 0; // Back to Straight-edge
        compare(Labels.capacity, 8);
        tryVerify(() => !Labels.rendering, 10000);

        Labels.grayscale = true;
        Labels.copies = 2;
        Labels.selectedPrinter = "Proof_Laser";
        verify(Labels.lpCommandPreview.includes("media=A4"));
        verify(Labels.lpCommandPreview.includes("print-scaling=none"));
        verify(Labels.lpCommandPreview.includes("fit-to-page=false"));
        verify(Labels.lpCommandPreview.includes("ColorModel=Gray"));

        act(win, KeyRouter.ExportSync); // S = print
        tryVerify(() => !Labels.printing && fakeLabelPrinter.logText().length > 0, 5000);
        const logged = fakeLabelPrinter.logText();
        verify(logged.includes("Proof_Laser"));
        verify(logged.includes("media=A4"));
        verify(logged.includes("print-scaling=none"));
        verify(logged.includes("fit-to-page=false"));
        verify(logged.includes("print-color-mode=monochrome"));
        verify(logged.includes("ColorModel=Gray"));
        verify(logged.includes("-n\n2"));

        // Batch reorder & remove.
        const firstTitle = Labels.batch.get(0).title;
        Labels.moveItem(0, 1);
        compare(Labels.batch.get(1).title, firstTitle);
        Labels.removeAt(0);
        compare(Labels.batch.count, 1);
        act(win, KeyRouter.ClearQueue); // X = clear
        compare(Labels.batch.count, 0);
        tryCompare(Labels, "pageCount", 0, 5000);
    }

    function test_folderPickerAndTestSheet() {
        const win = createTemporaryObject(mainComp, tc);
        win.showScreen(Main.LabelsScreen);
        const lv = win.labelsView;

        // Switch to Folder source (`o`) and scan the fixture directory (`Radiohead/Kid A/01.flac`).
        act(win, KeyRouter.ToggleOnDevice);
        compare(lv.sourceTab, LabelsView.FolderSource);
        Labels.folderRoot = fixtureDir;
        tryVerify(() => !Labels.scanningFolder && Labels.folderModel.count >= 1, 5000);

        // Row 0 is artist "Radiohead"; Enter expands it so "Kid A" appears at row 1.
        compare(Labels.folderModel.get(0).isArtist, true);
        compare(Labels.folderModel.get(0).name, "Radiohead");
        act(win, KeyRouter.Activate);
        tryCompare(Labels.folderModel, "count", 2, 2000);
        compare(Labels.folderModel.get(1).isArtist, false);
        compare(Labels.folderModel.get(1).name, "Kid A");

        // Move down to "Kid A" and add it to the batch.
        act(win, KeyRouter.MoveDown);
        act(win, KeyRouter.Activate);
        tryCompare(Labels.batch, "count", 1, 5000);
        tryVerify(() => !Labels.rendering && Labels.pageCount === 1, 10000);

        // Preview the 2-page calibration test sheet and flip pages with keyboard.
        Labels.previewTestSheet();
        verify(Labels.testSheetMode);
        tryVerify(() => !Labels.rendering && Labels.pageCount === 2, 10000);
        compare(Labels.currentPage, 0);
        act(win, KeyRouter.MoveRight); // focus preview
        compare(lv.focusedPane, LabelsView.Preview);
        act(win, KeyRouter.MoveRight); // page 2
        compare(Labels.currentPage, 1);
        act(win, KeyRouter.MoveLeft); // page 1
        compare(Labels.currentPage, 0);

        // Esc exits test-sheet mode first (stays on LabelsScreen), second Esc returns to Menu.
        act(win, KeyRouter.Back);
        verify(!Labels.testSheetMode);
        compare(win.currentScreen, Main.LabelsScreen);
        act(win, KeyRouter.Back);
        compare(win.currentScreen, Main.MenuScreen);
    }

    function test_crossScreenShortcutsAndMiniDiscLabel() {
        const win = createTemporaryObject(mainComp, tc);
        tryVerify(() => Labels.libraryModel.count >= 4, 5000);

        // 1. Library album context menu contains "Add to MD Labels" and triggers adding + toast.
        const firstArtist = Labels.libraryModel.get(0);
        const entries = ContextMenus.itemEntries("artist", firstArtist.artistId, firstArtist.name);
        const labelEntry = entries.find(e => e.text === "Add to MD Labels");
        verify(labelEntry !== undefined);
        labelEntry.onTriggered();
        tryVerify(() => Labels.batch.count >= 1, 5000);

        // 2. Export browse menu also offers "Add to MD Labels".
        const expEntries = win.exportView.browseEntries("artist", firstArtist.artistId, firstArtist.name);
        verify(expEntries.some(e => e.text === "Add to MD Labels"));

        // 3. MiniDisc custom disc label creation (as used by MiniDiscPane's "Label disc" button / disc menu).
        const before = Labels.batch.count;
        Labels.addCustomDisc("Live Mix 99", "MiniDisc", [
            { title: "Intro", durationMs: 90000 },
            { title: "Main Theme", durationMs: 245000 },
        ]);
        compare(Labels.batch.count, before + 1);
        compare(Labels.batch.get(before).title, "Live Mix 99");
        compare(Labels.batch.get(before).sourceKind, "minidisc");
        tryVerify(() => !Labels.rendering && Labels.pageCount >= 1, 10000);
    }

    function test_inlineStylingCropAndFindCover() {
        const win = createTemporaryObject(mainComp, tc);
        win.showScreen(Main.LabelsScreen);
        const lv = win.labelsView;
        tryVerify(() => Labels.libraryModel.count >= 4, 5000);

        // Expand Radiohead and add OK Computer + Kid A.
        let rh = -1;
        for (let i = 0; i < Labels.libraryModel.count; ++i) {
            if (Labels.libraryModel.get(i).name === "Radiohead") { rh = i; break; }
        }
        verify(rh >= 0);
        Labels.toggleLibraryArtist(rh);
        Labels.addLibraryAlbum(Labels.libraryModel.get(rh + 1).albumId);
        Labels.addLibraryAlbum(Labels.libraryModel.get(rh + 2).albumId);
        tryCompare(Labels.batch, "count", 2, 5000);
        tryVerify(() => !Labels.rendering && Labels.previewRevision > 0, 10000);

        // Open inline Style drawer.
        const styleBtn = findChild(lv, "stylePanelToggle");
        verify(styleBtn !== null && styleBtn.visible);
        mouseClick(styleBtn);
        verify(lv.stylePanelOpen);
        const drawer = findChild(lv, "labelStyleDrawer");
        verify(drawer !== null && drawer.visible);
        verify(Labels.selectedAlbumId > 0);
        verify(!Labels.selectedHasCustomStyle);

        // Tweak spine text, front layout (Fill), disc/front crop focus, tracklist options, fonts, and colours.
        const revBefore = Labels.previewRevision;
        Labels.selectedSpineText = "RH · OKC";
        Labels.selectedFrontLayout = 2; // Fill
        Labels.selectedDiscFocus = 0.25;
        Labels.selectedFrontFocus = 0.75;
        Labels.selectedColumns = 2;
        Labels.selectedDurations = false;
        Labels.selectedUppercase = false;
        Labels.selectedNumbering = 1;
        Labels.selectedSpineFont = "CrimsonText-SemiBold";
        Labels.selectedTitleFont = "CrimsonText-Bold";
        Labels.selectedTextFont = "SpaceMono-Regular";
        Labels.selectedBg = "#121520";
        Labels.selectedFg = "#f5f5f5";
        Labels.selectedAccent = "#e0a030";

        verify(Labels.selectedHasCustomStyle);
        tryVerify(() => !Labels.rendering && Labels.previewRevision > revBefore, 10000);

        if (screenshotDir !== "") {
            wait(100);
            grabImage(win.contentItem.parent).save(screenshotDir + "/labels-style-drawer.png");
        }

        // Quick "Find cover…" opens ArtworkFinderDialog for this library album.
        const artBtn = findChild(lv, "labelFindArtButton");
        verify(artBtn !== null && artBtn.visible);
        // Wait for the newly-opened style drawer's ColumnLayout to finish polishing before clicking.
        tryVerify(() => artBtn.y > 0 && artBtn.width > 0, 2000);
        mouseClick(artBtn);
        tryCompare(win.artworkFinderDialog, "opened", true, 3000);
        win.artworkFinderDialog.close();
        tryCompare(win.artworkFinderDialog, "visible", false, 3000);

        // Reset auto restores auto-palette and clears spine override.
        const revStyled = Labels.previewRevision;
        const resetBtn = findChild(lv, "resetStyleButton");
        verify(resetBtn !== null && resetBtn.enabled);
        mouseClick(resetBtn);
        compare(Labels.selectedSpineText, "");
        verify(!Labels.selectedHasCustomStyle);
        tryVerify(() => !Labels.rendering && Labels.previewRevision > revStyled, 10000);

        // Esc closes Style drawer first (stays on LabelsScreen).
        act(win, KeyRouter.Back);
        verify(!lv.stylePanelOpen);
        compare(win.currentScreen, Main.LabelsScreen);
    }
}
