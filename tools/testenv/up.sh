#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A throwaway Matrix test environment for kmuks: a Synapse homeserver in Podman on 127.0.0.1:8008
# and a gomuks backend on 127.0.0.1:29325, logged in as @alice:localhost, with a few rooms and
# messages from @bob:localhost. Nothing touches real accounts.
#
#   tools/testenv/up.sh        start (and on first run, create and seed) the environment
#   tools/testenv/down.sh      stop it; add --purge to delete all its data
#
# Environment:
#   KMUKS_TESTENV   where everything lives (default: $XDG_CACHE_HOME/kmuks-testenv)
#   GOMUKS_SRC      gomuks source to build from (default: ../gomuks next to this repo)
#
# gomuks web login: alice / alicepass. Matrix users: alice / alicepass, bob / bobpass.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
ENV_DIR=${KMUKS_TESTENV:-${XDG_CACHE_HOME:-$HOME/.cache}/kmuks-testenv}
GOMUKS_SRC=${GOMUKS_SRC:-$repo/../gomuks}
HS=http://127.0.0.1:8008
GMX=http://127.0.0.1:29325
CONTAINER=kmuks-testenv-synapse

mkdir -p "$ENV_DIR"
log() { printf '==> %s\n' "$*"; }

# --- Synapse -------------------------------------------------------------------------------
if [[ ! -f $ENV_DIR/synapse/homeserver.yaml ]]; then
    log "Generating Synapse config"
    mkdir -p "$ENV_DIR/synapse"
    podman run --rm -v "$ENV_DIR/synapse":/data:Z \
        -e SYNAPSE_SERVER_NAME=localhost -e SYNAPSE_REPORT_STATS=no \
        docker.io/matrixdotorg/synapse:latest generate >/dev/null
    # The generated files belong to the container's user; append as that user.
    podman unshare sh -c "cat >> '$ENV_DIR/synapse/homeserver.yaml'" <<'YAML'
enable_registration: false
rc_message: {per_second: 1000, burst_count: 1000}
rc_registration: {per_second: 1000, burst_count: 1000}
rc_login:
  address: {per_second: 1000, burst_count: 1000}
  account: {per_second: 1000, burst_count: 1000}
  failed_attempts: {per_second: 1000, burst_count: 1000}
rc_joins:
  local: {per_second: 1000, burst_count: 1000}
rc_invites: {per_room: {per_second: 1000, burst_count: 1000}, per_user: {per_second: 1000, burst_count: 1000}, per_issuer: {per_second: 1000, burst_count: 1000}}
rc_room_creation: {per_second: 1000, burst_count: 1000}
YAML
fi

if ! podman container exists $CONTAINER; then
    podman create --name $CONTAINER -p 127.0.0.1:8008:8008 \
        -v "$ENV_DIR/synapse":/data:Z docker.io/matrixdotorg/synapse:latest >/dev/null
fi
if [[ $(podman inspect -f '{{.State.Running}}' $CONTAINER) != true ]]; then
    log "Starting Synapse"
    podman start $CONTAINER >/dev/null
fi
for _ in $(seq 60); do
    curl -fs $HS/_matrix/client/versions >/dev/null && break
    sleep 1
done
curl -fs $HS/_matrix/client/versions >/dev/null || { echo "Synapse did not come up" >&2; exit 1; }

register() { # <user> <password>
    podman exec $CONTAINER register_new_matrix_user -c /data/homeserver.yaml \
        -u "$1" -p "$2" --no-admin $HS >/dev/null 2>&1 || true
}

# --- gomuks --------------------------------------------------------------------------------
if [[ ! -x $ENV_DIR/gomuks || -n ${REBUILD_GOMUKS:-} ]]; then
    log "Building gomuks from $GOMUKS_SRC"
    rm -rf "$ENV_DIR/gomuks-src"
    git clone -q "$GOMUKS_SRC" "$ENV_DIR/gomuks-src"
    mkdir -p "$ENV_DIR/gomuks-src/web/dist" && touch "$ENV_DIR/gomuks-src/web/dist/empty"
    (cd "$ENV_DIR/gomuks-src" && GOEXPERIMENT=jsonv2 go build -tags "sqlite_fts5 goolm" -o "$ENV_DIR/gomuks" ./cmd/gomuks)
fi

export GOMUKS_ROOT=$ENV_DIR/gomuks-root
if [[ ! -f $GOMUKS_ROOT/config/config.yaml ]]; then
    log "Configuring gomuks"
    mkdir -p "$GOMUKS_ROOT/config"
    hash=$(htpasswd -nbBC 12 x alicepass | cut -d: -f2)
    cat > "$GOMUKS_ROOT/config/config.yaml" <<YAML
web:
  listen_address: 127.0.0.1:29325
  username: alice
  password_hash: '$hash'
YAML
fi

if ! curl -s -o /dev/null $GMX/_gomuks/auth; then
    log "Starting gomuks (log: $ENV_DIR/gomuks.log)"
    nohup "$ENV_DIR/gomuks" > "$ENV_DIR/gomuks.log" 2>&1 &
    echo $! > "$ENV_DIR/gomuks.pid"
    for _ in $(seq 30); do curl -s -o /dev/null $GMX/_gomuks/auth && break; sleep 0.5; done
fi

token=$(curl -fs -X POST -u alice:alicepass "$GMX/_gomuks/auth?output=json&no_prompt=true" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["token"])')
gexec() { # <command> <json>
    curl -fsS -X POST -H "Cookie: gomuks_auth=$token" -H 'Content-Type: application/json' \
        --data "$2" "$GMX/_gomuks/exec/$1"
}

# --- First-run seeding ---------------------------------------------------------------------
if [[ ! -f $ENV_DIR/seeded ]]; then
    log "Registering Matrix users"
    register alice alicepass
    register bob bobpass

    log "Logging gomuks in as @alice:localhost"
    gexec login '{"homeserver_url":"'$HS'","username":"alice","password":"alicepass"}' >/dev/null
    sleep 3

    # gomuks only sends the initial sync to clients once the session is verified: set up
    # cross-signing with a fresh recovery key (saved for reference).
    log "Bootstrapping cross-signing"
    gexec generate_recovery_key '{"passphrase":""}' > "$ENV_DIR/recovery-key.json"
    python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); d["account_password"]="alicepass"; print(json.dumps(d))' \
        "$ENV_DIR/recovery-key.json" > "$ENV_DIR/reset-encryption.json"
    gexec reset_encryption "@$ENV_DIR/reset-encryption.json" >/dev/null
    rm -f "$ENV_DIR/reset-encryption.json"

    log "Seeding rooms as @bob:localhost"
    python3 "$here/seed.py" "$HS" "$GMX" "$token"
    touch "$ENV_DIR/seeded"
fi

log "Ready"
echo "    gomuks:  $GMX   (web login alice / alicepass)"
echo "    synapse: $HS   (@alice:localhost / alicepass, @bob:localhost / bobpass)"
