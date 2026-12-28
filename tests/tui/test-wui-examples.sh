#!/usr/bin/env bash
# requires: httpserver
# The small examples with a shared state (examples/wui/), started as they say it and used by
# two people: wui-examples-check.js. The large one has test-wui-tickets.sh.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

tmp=$(mktemp -d); srv_pid=""
trap '[ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

example() {   # example <name>: its folder, and the name of the shared document in it
    local dir="../../examples/wui/$1"
    QOREJS_TRUSTED_PROXY=127.0.0.1 QOREJS_PROXY_USER_HEADER=X-Remote-User QOREJS_QR=0 \
        "$BIN" --serve-web "$dir/app.qml" 127.0.0.1:0 --web-root "$dir/web" --shared-state "$dir/$1.qml" >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    local port=""
    for _ in $(seq 1 200); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || die "$1: server exited early"
        sleep 0.05
    done
    [ -n "$port" ] || die "$1: server never announced a port"
    timeout 40 "$BIN" wui-examples-check.js "$1" "127.0.0.1:$port" >"$tmp/out" 2>&1
    grep '^PASS' "$tmp/out" | sed "s/^PASS/  PASS $1:/"
    grep -q 'EXAMPLE OK' "$tmp/out" || { cat "$tmp/out"; die "$1"; }
    grep -i 'error\|warn\|undefined\|⚠' "$tmp/srv.log" && die "$1: the server complained"
    kill "$srv_pid" 2>/dev/null; wait "$srv_pid" 2>/dev/null; srv_pid=""
}

example poll
example thermostat
example settings
echo "OK"
