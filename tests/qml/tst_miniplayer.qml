// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtTest
import MusicMdManager

// M17: Compact floating mini-player (physical MD Visualizer player + Winamp Windowshade bar)
// and its integration with Main.
TestCase {
    id: tc
    name: "MiniPlayer"
    when: windowShown
    width: 480
    height: 360
    visible: true

    Component {
        id: miniComp
        MiniPlayerWindow {
            visible: true
        }
    }

    Component {
        id: mainComp
        Main {}
    }

    Component {
        id: playlistComp
        PlaylistPage {
            y: 120
            width: 900
            height: 260
        }
    }

    SignalSpy {
        id: expandSpy
    }
    SignalSpy {
        id: closeSpy
    }

    function cleanup() {
        Playback.stop();
        Playback.clearQueue();
        Playback.analyzerEnabled = true;
        Playback.discSpinEnabled = true;
        Playback.windowVisible = true;
    }

    function playFixtureTrack() {
        // Kid A / 01.flac is the fixture's only real audio file.
        const id = Library.createPlaylist("mini-tmp", [fixtureDir + "/Radiohead/Kid A/01.flac"]);
        verify(id > 0);
        const playlist = createTemporaryObject(playlistComp, tc, { playlistId: id, playlistName: "mini-tmp", itemCount: 1 });
        tryCompare(playlist, "trackCount", 1);
        playlist.activateCurrent();
        tryCompare(Playback, "playing", true);
        verify(Library.deletePlaylist(id));
    }

    function test_windowPropertiesAndModes() {
        const w = createTemporaryObject(miniComp, tc);
        tryCompare(w, "windowShown", true);

        // Distinct title for KWin Wayland rules + frameless / stays-on-top flags for X11.
        compare(w.title, "MaxiDisc Mini");
        verify((w.flags & Qt.FramelessWindowHint) !== 0);
        verify((w.flags & Qt.WindowStaysOnTopHint) !== 0);

        // Full mode: physical MD Visualizer player silhouette.
        compare(w.width, w.fullWidth);
        compare(w.height, w.fullHeight);
        verify(!w.shaded);
        verify(w.deckVisible);
        verify(findChild(w, "miniMdPlayer").visible);
        verify(!w.player.discVisible);
        verify(!w.sideLcd.active);

        // Windowshade toggle shrinks to compact 384×34 bar and pauses MD player animations.
        const shadeBtn = findChild(w, "miniShadeButton");
        mouseClick(shadeBtn);
        verify(w.shaded);
        compare(w.width, w.shadeWidth);
        compare(w.height, w.shadeHeight);
        verify(!w.deckVisible);
        verify(!w.player.animationsEnabled);
        compare(findChild(w, "shadeTrackLabel").text, "NOT PLAYING");
        compare(findChild(w, "shadeTimeLabel").text, "--:--");

        // Toggle back to full MD player via `s` key action.
        w.handleAction(KeyRouter.Skip);
        verify(!w.shaded);
        compare(w.width, w.fullWidth);
        compare(w.height, w.fullHeight);
        verify(w.deckVisible);
        verify(w.player.animationsEnabled);
    }

    function test_mdPlayerControlsAndWindowshade() {
        playFixtureTrack();
        const w = createTemporaryObject(miniComp, tc);
        tryCompare(w, "windowShown", true);

        // Loaded cartridge mirrors Playback and spins under the smoked lid.
        verify(w.player.discVisible);
        verify(w.sideLcd.active);
        compare(w.player.disc.title, "Kid A");
        tryCompare(w.disc, "wantSpin", true);

        // DISPLAY key cycles side LCD: 0 elapsed → 1 remaining → 2 title → 0.
        compare(w.player.displayMode, 0);
        const displayKey = findChild(w, "keyDisplay");
        mouseClick(displayKey);
        compare(w.player.displayMode, 1);
        verify(w.sideLcd.readout.startsWith("-"));
        mouseClick(displayKey);
        compare(w.player.displayMode, 2);
        compare(w.sideLcd.readout, "Everything in Its Right Place");
        mouseClick(displayKey);
        compare(w.player.displayMode, 0);

        if (screenshotDir !== "") {
            wait(160);
            const shotFull = grabImage(w.contentItem);
            shotFull.save(screenshotDir + "/miniplayer-full.png");
        }

        // Shade mode pauses spinning disc and side LCD animations.
        w.shaded = true;
        verify(!w.deckVisible);
        verify(!w.disc.wantSpin);
        verify(!w.player.animationsEnabled);
        const shadeTime = findChild(w, "shadeTimeLabel");
        tryVerify(() => shadeTime.visible && shadeTime.width > 0);
        compare(findChild(w, "shadeTrackLabel").text, "Everything in Its Right Place — Radiohead");
        verify(!w.showRemaining);
        mouseClick(shadeTime);
        verify(w.showRemaining);
        verify(shadeTime.text.startsWith("-"));
        mouseClick(shadeTime);
        verify(!w.showRemaining);

        if (screenshotDir !== "") {
            wait(60);
            const shotShade = grabImage(w.contentItem);
            shotShade.save(screenshotDir + "/miniplayer-shade.png");
        }

        // Unshade resumes the physical MD player.
        w.shaded = false;
        verify(w.deckVisible);
        tryCompare(w.disc, "wantSpin", true);

        // Bezel PAUSE key pauses and resumes playback.
        mouseClick(findChild(w, "keyPause"));
        tryCompare(Playback, "paused", true);
        mouseClick(findChild(w, "keyPause"));
        tryCompare(Playback, "playing", true);

        // Shuttle jog wheel: middle click toggles play/pause, scroll wheel scrubs position.
        const jog = findChild(w, "jogLever");
        mouseClick(jog, jog.width / 2, jog.height / 2);
        tryCompare(Playback, "paused", true);
        mouseClick(jog, jog.width / 2, jog.height / 2);
        tryCompare(Playback, "playing", true);
        const beforeStep = jog.knurlStep;
        mouseWheel(jog, jog.width / 2, jog.height / 2, 0, 120);
        compare(jog.knurlStep, beforeStep + 1);
        mouseWheel(jog, jog.width / 2, jog.height / 2, 0, -120);
        compare(jog.knurlStep, beforeStep);

        // Bezel VOL − / + keys and keyboard - / = nudge volume.
        const oldVol = Playback.volume;
        Playback.volume = 0.5;
        mouseClick(findChild(w, "keyVolUp"));
        verify(Playback.volume > 0.52);
        mouseClick(findChild(w, "keyVolDown"));
        verify(Math.abs(Playback.volume - 0.5) < 0.03);
        w.handleAction(KeyRouter.VolumeUp);
        verify(Playback.volume > 0.52);
        w.handleAction(KeyRouter.VolumeDown);
        verify(Math.abs(Playback.volume - 0.5) < 0.03);
        Playback.volume = oldVol;

        // Expand & Close buttons + Esc / m / Ctrl+M actions emit signals.
        expandSpy.target = w;
        expandSpy.signalName = "expandRequested";
        expandSpy.clear();
        closeSpy.target = w;
        closeSpy.signalName = "closeRequested";
        closeSpy.clear();

        mouseClick(findChild(w, "miniExpandButton"));
        compare(expandSpy.count, 1);
        w.handleAction(KeyRouter.Back);
        compare(expandSpy.count, 2);
        w.handleAction(KeyRouter.MountToggle);
        compare(expandSpy.count, 3);
        w.handleAction(KeyRouter.ToggleMiniPlayer);
        compare(expandSpy.count, 4);

        mouseClick(findChild(w, "miniCloseButton"));
        compare(closeSpy.count, 1);

        // Bezel STOP stops playback while keeping the cartridge seated.
        mouseClick(findChild(w, "keyStop"));
        tryCompare(Playback, "playing", false);
        verify(!Playback.paused);
        verify(w.player.discVisible);

        // OPEN slide ejects (opens lid); sliding OPEN again expands back to full window.
        w.handleAction(KeyRouter.Eject);
        verify(w.ejected);
        verify(!w.player.discVisible);
        tryVerify(() => w.lidOpen > 0.5, 1000);
        w.handleAction(KeyRouter.Eject);
        compare(expandSpy.count, 5);
    }

    function test_mainWindowSwapAndShortcuts() {
        const win = createTemporaryObject(mainComp, tc);
        tryCompare(win, "windowShown", true);
        verify(!win.miniPlayerOpen);
        verify(!win.miniPlayer.visible);
        verify(Playback.windowVisible);

        // Toggle into mini-player via TransportBar button.
        const btn = findChild(win, "miniPlayerButton");
        verify(btn !== null);
        mouseClick(btn);

        tryCompare(win, "miniPlayerOpen", true);
        tryCompare(win.miniPlayer, "visible", true);
        tryCompare(win, "visible", false);
        // Must not be transient for Main (so Wayland/KWin treats it as an independent Normal Window).
        compare(win.miniPlayer.transientParent, null);
        // Main is hidden, but mini-player is un-shaded, so Playback.windowVisible stays true.
        verify(!win.windowShown);
        verify(win.miniPlayer.deckVisible);
        verify(Playback.windowVisible);

        // Main's hidden transport bar analyzer does not tick while Main is hidden.
        const mainAnalyzer = findChild(win, "audioAnalyzer");
        verify(mainAnalyzer !== null);
        verify(!mainAnalyzer.shown);
        verify(!mainAnalyzer.ticking);

        // Shading the mini-player drops Playback.windowVisible to false (zero wasted GStreamer spectrum work).
        win.miniPlayer.shaded = true;
        verify(!win.miniPlayer.deckVisible);
        verify(!Playback.windowVisible);
        win.miniPlayer.shaded = false;
        verify(Playback.windowVisible);

        // MPRIS Raise while in mini-player keeps Main hidden and raises mini-player.
        win.raiseApp();
        verify(win.miniPlayerOpen);
        verify(win.miniPlayer.visible);
        verify(!win.visible);

        // Expanding mini-player restores Main and hides mini-player.
        win.miniPlayer.expandRequested();
        tryCompare(win, "miniPlayerOpen", false);
        tryCompare(win, "visible", true);
        tryCompare(win.miniPlayer, "visible", false);
        verify(Playback.windowVisible);

        // `m` outside Export toggles mini-player.
        win.showScreen(Main.LibraryScreen);
        win.handleAction(KeyRouter.MountToggle);
        verify(win.miniPlayerOpen);
        win.exitMiniPlayer();
        verify(!win.miniPlayerOpen);

        // On Export screen, `m` stays reserved for MountToggle; Ctrl+M opens mini-player.
        win.showScreen(Main.ExportScreen);
        win.handleAction(KeyRouter.MountToggle);
        verify(!win.miniPlayerOpen);
        win.handleAction(KeyRouter.ToggleMiniPlayer);
        verify(win.miniPlayerOpen);
        win.exitMiniPlayer();
        verify(!win.miniPlayerOpen);
    }
}
