# kmuks

A native Linux client for [gomuks](https://github.com/gomuks/gomuks), the always-on Matrix client,
built with Qt 6 and Kirigami for KDE Plasma.

gomuks does the Matrix work (sync, end-to-end encryption, push) on a server you run; kmuks connects
to it and is the desktop counterpart of [xmuks](https://github.com/ricardo-duarte-av/xmuks) for
Android, aiming for feature parity with it.

**Status:** project skeleton. Nothing connects to gomuks yet.

## Download

Every push to `main` replaces the [continuous pre-release](../../releases/tag/continuous) with:

- `kmuks-*-x86_64.AppImage`: make it executable and run it. Needs glibc 2.39 or newer (Fedora 40+,
  Ubuntu 24.04+, Debian 13+, current Arch).
- `kmuks-x86_64.flatpak`: `flatpak install --user kmuks-x86_64.flatpak`.

Builds of other branches and pull requests are attached to their workflow runs as artifacts.

## Building

Requires CMake 3.25+, Qt 6.8+ and KDE Frameworks 6.10+.

### Fedora / Nobara

```sh
sudo dnf install cmake ninja-build gcc-c++ gettext extra-cmake-modules \
    qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel \
    kf6-kirigami-devel kf6-kirigami-addons-devel kf6-ki18n-devel kf6-kcoreaddons-devel \
    kf6-kdbusaddons-devel kf6-knotifications-devel kf6-kwindowsystem-devel \
    kf6-kiconthemes-devel kf6-kconfigwidgets-devel kf6-qqc2-desktop-style

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/bin/kmuks
```

### AppImage

The AppImage is built in Ubuntu 24.04 with the KDE neon archive, the same way as in CI. Locally,
with Podman (or Docker):

```sh
podman run --rm -v "$PWD":/src:Z -w /src ubuntu:24.04 bash -c '
    apt-get update && apt-get install -y git &&
    git config --global --add safe.directory /src &&
    packaging/appimage/install-deps.sh &&
    packaging/appimage/build-appimage.sh'
```

### Flatpak

```sh
flatpak-builder --user --install-deps-from=flathub --force-clean --install \
    build-flatpak packaging/flatpak/pt.aguiarvieira.kmuks.json
flatpak run pt.aguiarvieira.kmuks
```

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).
