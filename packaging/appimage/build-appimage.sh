#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds kmuks and packages it as an AppImage. Run from the repository root on a system prepared
# by install-deps.sh (see packaging/appimage/README.md for running it locally in a container).
#
# Environment:
#   VERSION      version string for the file name (default: project version + git short hash)
#   UPDATE_INFO  AppImage update information to embed (default: none)
set -euo pipefail

APP_ID=pt.aguiarvieira.kmuks
ROOT=$(pwd)
BUILD_DIR=$ROOT/build-appimage
APPDIR=$ROOT/AppDir
TOOLS=$ROOT/packaging/appimage/tools
QMAKE=$(command -v qmake6 || echo /usr/lib/qt6/bin/qmake6)
QT_PLUGIN_DIR=$("$QMAKE" -query QT_INSTALL_PLUGINS)
QT_QML_DIR=$("$QMAKE" -query QT_INSTALL_QML)

# Running AppImages (linuxdeploy itself) without FUSE, as in containers.
export APPIMAGE_EXTRACT_AND_RUN=1

if [[ -z ${VERSION:-} ]]; then
    project_version=$(sed -n 's/^project(kmuks VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
    VERSION="$project_version-$(git rev-parse --short HEAD 2>/dev/null || echo local)"
    # Uncommitted changes: a name of its own, so a running build of the commit isn't overwritten.
    if [[ -n $(git status --porcelain --untracked-files=no 2>/dev/null) ]]; then
        VERSION="$VERSION-dev"
    fi
fi

echo "==> Building kmuks $VERSION"
rm -rf "$BUILD_DIR" "$APPDIR"
cmake -S . -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF
cmake --build "$BUILD_DIR"
DESTDIR=$APPDIR cmake --install "$BUILD_DIR"

echo "==> Fetching linuxdeploy"
mkdir -p "$TOOLS"
fetch() {
    [[ -x $TOOLS/$1 ]] || { curl -fsSL --retry 5 --retry-all-errors -o "$TOOLS/$1" "$2" && chmod +x "$TOOLS/$1"; }
}
fetch linuxdeploy-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
fetch linuxdeploy-plugin-qt-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
fetch linuxdeploy-plugin-appimage-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy-plugin-appimage/releases/download/continuous/linuxdeploy-plugin-appimage-x86_64.AppImage
# The AppImage runtime, kept here: appimagetool would otherwise download it on every build.
fetch runtime-x86_64 https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64
export LDAI_RUNTIME_FILE=$TOOLS/runtime-x86_64
export PATH=$TOOLS:$PATH

echo "==> Copying runtime plugins that the QML import scanner cannot see"
# These are loaded by name at runtime (style, platform, icon engine, input methods), so nothing
# imports them and linuxdeploy-plugin-qt would leave them out.
extra=()
copy_plugin() { # <path relative to the Qt plugin dir>
    local src=$QT_PLUGIN_DIR/$1
    if [[ -e $src ]]; then
        mkdir -p "$APPDIR/usr/plugins/$(dirname "$1")"
        cp -a "$src" "$APPDIR/usr/plugins/$1"
        extra+=("--deploy-deps-only=$APPDIR/usr/plugins/$1")
    else
        echo "warning: $src not found, skipping" >&2
    fi
}
copy_qml() { # <module path relative to the Qt QML dir>
    local src=$QT_QML_DIR/$1
    if [[ -d $src ]]; then
        mkdir -p "$APPDIR/usr/qml/$(dirname "$1")"
        cp -a "$src" "$APPDIR/usr/qml/$1"
        extra+=("--deploy-deps-only=$APPDIR/usr/qml/$1")
    else
        echo "warning: $src not found, skipping" >&2
    fi
}
copy_plugin platforms/libqwayland.so
copy_plugin wayland-shell-integration/libxdg-shell.so
copy_plugin wayland-decoration-client
copy_plugin wayland-graphics-integration-client
copy_plugin platformthemes/libqxdgdesktopportal.so
copy_plugin platforminputcontexts
copy_plugin styles/breeze6.so
copy_plugin kf6/kirigami/platform/org.kde.desktop.so
copy_plugin kiconthemes6/iconengines/KIconEnginePlugin.so
copy_plugin iconengines/libqsvgicon.so
# KWindowSystem: without its Wayland plugin, activating the window (from a notification) does nothing.
copy_plugin kf6/kwindowsystem

# Notification sounds: libcanberra loads its output driver from a path fixed at build time
# (Debian's), which a host like Fedora doesn't have. Bundle the PulseAudio one (PipeWire speaks
# it too); libcanberra is patched below to look for it inside the bundle.
canberra_dir=/usr/lib/x86_64-linux-gnu/libcanberra-0.30
if [[ -e $canberra_dir/libcanberra-pulse.so ]]; then
    mkdir -p "$APPDIR/usr/lib/libcanberra-0.30"
    cp -a "$canberra_dir/libcanberra-pulse.so" "$APPDIR/usr/lib/libcanberra-0.30/"
    extra+=("--deploy-deps-only=$APPDIR/usr/lib/libcanberra-0.30/libcanberra-pulse.so")
else
    echo "warning: $canberra_dir/libcanberra-pulse.so not found, no notification sounds" >&2
fi
copy_plugin imageformats
copy_plugin tls
# Qt Multimedia picks its backend by name: FFmpeg, for video thumbnails.
copy_plugin multimedia/libffmpegmediaplugin.so

# HTTPS: Qt's OpenSSL backend dlopens libssl by name, so linuxdeploy can't see it. libcrypto is
# bundled anyway (Kerberos pulls it in), and a host libssl next to it would be a version mismatch:
# bundle both from the same build. Qt finds the host's CA certificates itself.
extra+=("--library=/usr/lib/x86_64-linux-gnu/libssl.so.3" "--library=/usr/lib/x86_64-linux-gnu/libcrypto.so.3")
copy_qml org/kde/desktop
copy_qml org/kde/qqc2desktopstyle
copy_qml org/kde/sonnet

# Notification events, looked up by KNotifications at run time.
mkdir -p "$APPDIR/usr/share/knotifications6"
cp "$ROOT/data/kmuks.notifyrc" "$APPDIR/usr/share/knotifications6/"

# Sourced by AppRun before it starts the binary. Points Qt at the bundled plugins and QML
# modules only: the host's are built against a different Qt and must never be loaded.
mkdir -p "$APPDIR/apprun-hooks"
cat > "$APPDIR/apprun-hooks/00-kmuks-env.sh" <<'HOOK'
kmuks_appdir=${APPDIR:-$this_dir}
export QT_PLUGIN_PATH="$kmuks_appdir/usr/plugins"
export QML_IMPORT_PATH="$kmuks_appdir/usr/qml"
unset QML2_IMPORT_PATH
# The bundled data (notification events, icons) first; the host's after it.
export XDG_DATA_DIRS="$kmuks_appdir/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
HOOK

# linuxdeploy puts the SVG at the AppDir root, but appimagetool wants a PNG there for .DirIcon.
cp "$APPDIR/usr/share/icons/hicolor/256x256/apps/$APP_ID.png" "$APPDIR/$APP_ID.png"

echo "==> Deploying"
export QMAKE
export QML_SOURCES_PATHS=$ROOT/src/qml
export LINUXDEPLOY_OUTPUT_VERSION=$VERSION
[[ -n ${UPDATE_INFO:-} ]] && export UPDATE_INFORMATION=$UPDATE_INFO

linuxdeploy-x86_64.AppImage \
    --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/$APP_ID.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/$APP_ID.svg" \
    --executable "$APPDIR/usr/bin/kmuks" \
    "${extra[@]}" \
    --plugin qt

# libcanberra opens its driver from an absolute path fixed at build time; glibc expands $ORIGIN
# in dlopen() names, so point it next to the bundled libltdl (same length or shorter, NUL-padded).
python3 - "$APPDIR/usr/lib/libcanberra.so.0" <<'PATCH'
import sys
path = sys.argv[1]
old = b"/usr/lib/x86_64-linux-gnu/libcanberra-0.30/libcanberra-%s"
new = b"$ORIGIN/libcanberra-0.30/libcanberra-%s"
data = open(path, "rb").read()
if old in data:
    open(path, "wb").write(data.replace(old, new + b"\0" * (len(old) - len(new))))
    print("patched", path)
else:
    print("warning: libcanberra driver path not found, notification sounds may not work", file=sys.stderr)
PATCH

linuxdeploy-x86_64.AppImage --appdir "$APPDIR" --output appimage

ls -l kmuks-*.AppImage*
