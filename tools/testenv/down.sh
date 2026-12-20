#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Stops the test environment started by up.sh. --purge also deletes all of its data.
set -euo pipefail
ENV_DIR=${KMUKS_TESTENV:-${XDG_CACHE_HOME:-$HOME/.cache}/kmuks-testenv}
if [[ -f $ENV_DIR/gomuks.pid ]]; then
    kill "$(cat "$ENV_DIR/gomuks.pid")" 2>/dev/null || true
    rm -f "$ENV_DIR/gomuks.pid"
fi
podman stop -i kmuks-testenv-synapse >/dev/null
if [[ ${1:-} == --purge ]]; then
    podman rm -i kmuks-testenv-synapse >/dev/null
    podman unshare rm -rf "$ENV_DIR"
fi
