#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Installs the build dependencies for the AppImage into an Ubuntu 24.04 (noble) system, using
# the KDE neon "user" archive for current Qt 6 and KDE Frameworks 6. Meant for a throwaway
# container (CI, or `podman run ubuntu:24.04`), not for a desktop machine.
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive

apt-get update
apt-get install -y --no-install-recommends ca-certificates curl gnupg

curl -fsSL --retry 5 --retry-all-errors https://archive.neon.kde.org/public.key | gpg --dearmor -o /usr/share/keyrings/neon-archive.gpg
echo "deb [signed-by=/usr/share/keyrings/neon-archive.gpg] http://archive.neon.kde.org/user noble main" \
    > /etc/apt/sources.list.d/neon.list

apt-get update
apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build gettext git file patchelf desktop-file-utils appstream \
    kf6-extra-cmake-modules \
    qt6-base-dev qt6-declarative-dev qt6-svg-dev qt6-qpa-plugins qt6-wayland qt6-image-formats-plugins \
    qml6-module-qtqml qml6-module-qtqml-workerscript qml6-module-qtquick \
    qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-layouts \
    qml6-module-qtquick-window qml6-module-qtquick-dialogs qml6-module-qtquick-shapes \
    qml6-module-qtquick-effects qml6-module-qt-labs-platform qml6-module-qtcore \
    kf6-kirigami-dev qml6-module-org-kde-kirigami \
    kf6-kirigami-addons-dev qml6-module-org-kde-kirigami-addons-formcard qml6-module-org-kde-kirigami-addons-components \
    kf6-ki18n-dev kf6-kcoreaddons-dev qml6-module-org-kde-kcoreaddons \
    kf6-kdbusaddons-dev kf6-knotifications-dev kf6-kwindowsystem-dev kf6-kstatusnotifieritem-dev \
    kf6-kiconthemes-dev kf6-kiconthemes kf6-kconfigwidgets-dev \
    kf6-qqc2-desktop-style qml6-module-org-kde-sonnet kde-style-breeze kf6-breeze-icon-theme \
    qt6-multimedia-dev qml6-module-qtmultimedia \
    qtkeychain-qt6-dev libcanberra-pulse \
    fcitx5-frontend-qt6
