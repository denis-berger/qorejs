#!/usr/bin/env bash
# requires: httpserver
# The log of a served document (plans/009-tui-remote.md §6.4), as text beside the picture:
#   1. with QOREJS_SERVE_LOG=1 it arrives
#   2. what the host itself says does not, even if it is asked for by name
#   3. without the setting nothing does
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
srv_pid=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

start_host() {   # $1 = value for QOREJS_SERVE_LOG ("" = unset)
    : >"$srv_log"
    if [ -n "$1" ]; then
        QOREJS_SERVE_LOG="$1" "$BIN" --serve fixtures/serve-log-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
    else
        "$BIN" --serve fixtures/serve-log-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
    fi
    srv_pid=$!
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }
}

# --- 1 + 2: channel on ---------------------------------------------------------
start_host 1
out=$("$BIN" fixtures/serve-log-client.js "$port" expect-log 2>&1)
kill "$srv_pid" 2>/dev/null; srv_pid=""

printf '%s' "$out" | grep -q 'LOG_FRAME .*DEVICE_SAYS_HELLO' || {
    echo "FAIL: served document's log record never reached the peer"; echo "$out"; exit 1; }
if printf '%s' "$out" | grep -q 'NARRATION'; then
    echo "FAIL: host narration leaked onto the log channel"; echo "$out"; exit 1
fi

# --- 3: channel off (default) --------------------------------------------------
start_host ""
out=$("$BIN" fixtures/serve-log-client.js "$port" expect-none 2>&1)
kill "$srv_pid" 2>/dev/null; srv_pid=""

printf '%s' "$out" | grep -q 'NO_LOG' || {
    echo "FAIL: log frames shipped without QOREJS_SERVE_LOG"; echo "$out"; exit 1; }

echo "OK"
