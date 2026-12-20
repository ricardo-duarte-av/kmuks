#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compiles kmuks and runs the unit tests inside the AppImage build container, without installing
# any development packages on the host. The image is created on first use from
# packaging/appimage/install-deps.sh.
#
#   tools/build-in-container.sh            build + tests (build tree: build-container/)
#   tools/build-in-container.sh appimage   build the AppImage
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
# Tagged with the dependency script's hash: changing the dependencies builds a new image.
image=localhost/kmuks-appimage-deps:$(sha256sum "$repo/packaging/appimage/install-deps.sh" | cut -c1-12)
if ! podman image exists $image; then
    podman run --name kmuks-deps-build -v "$repo/packaging/appimage":/p:Z ubuntu:24.04 /p/install-deps.sh
    podman commit kmuks-deps-build $image
    podman rm kmuks-deps-build
fi
if [[ ${1:-} == appimage ]]; then
    cmd='packaging/appimage/build-appimage.sh'
else
    cmd='cmake -S . -B build-container -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON >/dev/null &&
         cmake --build build-container &&
         QT_QPA_PLATFORM=offscreen ctest --test-dir build-container --output-on-failure'
fi
podman run --rm -v "$repo":/src:Z -w /src $image bash -c "git config --global --add safe.directory /src && $cmd"
