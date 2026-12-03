#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build a self-contained x86_64 AppImage for MaxiDisc from a configured & built CMake build dir.
#
# Usage:
#   packaging/build-appimage.sh <build-dir> <output-dir> [version]
#
# Expects `linuxdeploy`, `linuxdeploy-plugin-qt`, and `appimagetool` on PATH (or set via
# LINUXDEPLOY / APPIMAGETOOL env vars) and `qmake6` / `qmake` on PATH (or QMAKE env var).
set -euo pipefail

if [[ $# -lt 2 ]]; then
    echo "Usage: $0 <build-dir> <output-dir> [version]" >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="$(cd "$1" && pwd)"
OUT_DIR="$(mkdir -p "$2" && cd "$2" && pwd)"
VERSION="${3:-0.1.2}"

LINUXDEPLOY="${LINUXDEPLOY:-linuxdeploy}"
APPIMAGETOOL="${APPIMAGETOOL:-appimagetool}"
if [[ -z "${QMAKE:-}" ]]; then
    QT_ROOT="${QT_ROOT_DIR:-${Qt6_DIR:-}}"
    if [[ -n "${QT_ROOT}" && -x "${QT_ROOT}/bin/qmake" ]]; then
        QMAKE="${QT_ROOT}/bin/qmake"
    else
        QMAKE="$(command -v qmake6 || command -v qmake)"
    fi
fi
export QMAKE
export APPIMAGE_EXTRACT_AND_RUN=1

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/maxidisc-appimage.XXXXXX")"
trap 'rm -rf "${WORK_DIR}"' EXIT
APPDIR="${WORK_DIR}/AppDir"
mkdir -p "${APPDIR}"

echo "==> Installing CMake build into ${APPDIR}/usr"
DESTDIR="${APPDIR}" cmake --install "${BUILD_DIR}" --prefix /usr

# Top-level icon + .DirIcon so file managers and AppImage launchers show the MaxiDisc icon.
cp "${REPO_ROOT}/assets/icons/music-md-manager-256.png" "${APPDIR}/music-md-manager.png"
ln -sf "music-md-manager.png" "${APPDIR}/.DirIcon"
cp "${REPO_ROOT}/packaging/music-md-manager.desktop" "${APPDIR}/music-md-manager.desktop"

# Deploy Qt 6 libraries, QML imports, and plugins via linuxdeploy + linuxdeploy-plugin-qt.
echo "==> Running linuxdeploy (Qt + atracdenc)"
export QML_SOURCES_PATHS="${REPO_ROOT}/src/ui/qml"
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqwayland-egl.so;libqxcb.so"
export LD_LIBRARY_PATH="/usr/local/lib:${LD_LIBRARY_PATH:-}"

"${LINUXDEPLOY}" \
    --appdir "${APPDIR}" \
    --executable "${APPDIR}/usr/bin/maxidisc" \
    --executable "${APPDIR}/usr/bin/atracdenc" \
    --desktop-file "${APPDIR}/usr/share/applications/music-md-manager.desktop" \
    --icon-file "${REPO_ROOT}/assets/icons/music-md-manager-256.png" \
    --plugin qt

# Ensure the exact Qt 6 runtime plugins we need are present (without unused DB/GTK3 drivers).
QT_PLUGINS_SRC="$("${QMAKE}" -query QT_INSTALL_PLUGINS)"
echo "==> Verifying Qt 6 plugins from ${QT_PLUGINS_SRC}"
copy_qt_plugins() {
    local subdir="$1"
    shift
    for p in "$@"; do
        if [[ -f "${QT_PLUGINS_SRC}/${subdir}/${p}" ]]; then
            mkdir -p "${APPDIR}/usr/plugins/${subdir}"
            cp -a "${QT_PLUGINS_SRC}/${subdir}/${p}" "${APPDIR}/usr/plugins/${subdir}/"
        fi
    done
}
copy_qt_plugins sqldrivers libqsqlite.so
copy_qt_plugins tls libqopensslbackend.so libqcertonlybackend.so
copy_qt_plugins imageformats libqjpeg.so libqpng.so libqgif.so libqico.so
copy_qt_plugins platformthemes libqxdgdesktopportal.so
copy_qt_plugins platforms libqwayland-generic.so libqwayland-egl.so libqwayland.so libqxcb.so libqoffscreen.so
copy_qt_plugins wayland-shell-integration libxdg-shell.so
copy_qt_plugins wayland-graphics-integration-client libqt-plugin-wayland-egl.so libshm-emulation-server.so

# Bundle GStreamer 1.0 audio/image plugins and gst-plugin-scanner.
GST_PLUGINS_SRC="$(pkg-config --variable=pluginsdir gstreamer-1.0)"
GST_SCANNER_SRC="$(pkg-config --variable=pluginscannerdir gstreamer-1.0 2>/dev/null || true)"
if [[ -z "${GST_SCANNER_SRC}" || ! -x "${GST_SCANNER_SRC}/gst-plugin-scanner" ]]; then
    GST_SCANNER_SRC="$(find /usr/lib /usr/libexec -name gst-plugin-scanner -type f 2>/dev/null | head -n 1 | xargs -r dirname)"
fi

echo "==> Bundling GStreamer plugins from ${GST_PLUGINS_SRC}"
GST_DEST="${APPDIR}/usr/lib/gstreamer-1.0"
mkdir -p "${GST_DEST}"

GST_PLUGINS=(
    # Core & playback
    libgstcoreelements.so
    libgstplayback.so
    libgsttypefindfunctions.so
    libgstautodetect.so
    libgstapp.so
    libgstgio.so
    # Audio filters, ReplayGain, spectrum analyser, tag parsers
    libgstaudioconvert.so
    libgstaudioresample.so
    libgstvolume.so
    libgstreplaygain.so
    libgstspectrum.so
    libgstaudioparsers.so
    libgstid3demux.so
    libgstapetag.so
    # Audio decoders, encoders, muxers/demuxers
    libgstflac.so
    libgstmpg123.so
    libgstlame.so
    libgstxingmux.so
    libgstwavparse.so
    libgstwavenc.so
    libgstogg.so
    libgstvorbis.so
    libgstopus.so
    libgstisomp4.so
    libgstfaad.so
    libgstlibav.so
    libgstaiff.so
    libgstalaw.so
    libgstmulaw.so
    # Audio outputs (PulseAudio/PipeWire-pulse + ALSA)
    libgstpulseaudio.so
    libgstalsa.so
    # Image scaling & encoding (ArtShrinker for DAP covers)
    libgstvideoconvertscale.so
    libgstvideoconvert.so
    libgstvideoscale.so
    libgstjpeg.so
    libgstpng.so
    libgstgdkpixbuf.so
)

DEPLOY_EXTRA_ARGS=()
for plugin in "${GST_PLUGINS[@]}"; do
    if [[ -f "${GST_PLUGINS_SRC}/${plugin}" ]]; then
        cp -a "${GST_PLUGINS_SRC}/${plugin}" "${GST_DEST}/"
    fi
done
DEPLOY_EXTRA_ARGS+=(--deploy-deps-only "${GST_DEST}")

if [[ -n "${GST_SCANNER_SRC}" && -x "${GST_SCANNER_SRC}/gst-plugin-scanner" ]]; then
    mkdir -p "${APPDIR}/usr/libexec/gstreamer-1.0"
    cp -a "${GST_SCANNER_SRC}/gst-plugin-scanner" "${APPDIR}/usr/libexec/gstreamer-1.0/"
    DEPLOY_EXTRA_ARGS+=(--deploy-deps-only "${APPDIR}/usr/libexec/gstreamer-1.0/gst-plugin-scanner")
fi

# Resolve shared-library dependencies of every bundled Qt plugin directory.
for plugin_dir in "${APPDIR}/usr/plugins/"*; do
    if [[ -d "${plugin_dir}" ]] && compgen -G "${plugin_dir}/*.so" >/dev/null; then
        DEPLOY_EXTRA_ARGS+=(--deploy-deps-only "${plugin_dir}")
    fi
done

echo "==> Resolving shared library dependencies for bundled plugins"
"${LINUXDEPLOY}" --appdir "${APPDIR}" "${DEPLOY_EXTRA_ARGS[@]}"

# Keep bundled plugin RPATHs pointing at AppDir/usr/lib so everything resolves cleanly.
for gst_so in "${GST_DEST}"/*.so; do
    [[ -f "${gst_so}" ]] && patchelf --set-rpath '$ORIGIN/..' "${gst_so}" 2>/dev/null || true
done

# Install our custom AppRun (replaces linuxdeploy's default AppRun so GST/Qt env vars are set).
install -Dm755 "${REPO_ROOT}/packaging/AppRun" "${APPDIR}/AppRun"

OUT_FILE="${OUT_DIR}/MaxiDisc-${VERSION}-x86_64.AppImage"
echo "==> Building ${OUT_FILE}"
ARCH=x86_64 "${APPIMAGETOOL}" --no-appstream "${APPDIR}" "${OUT_FILE}"
chmod +x "${OUT_FILE}"
echo "==> Done: ${OUT_FILE}"
