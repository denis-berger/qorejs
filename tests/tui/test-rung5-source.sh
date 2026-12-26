#!/usr/bin/env bash
# requires: httpserver
# Source serving on the state seam (plans/009-tui-remote.md §10.3): a client with NO
# local app.qml asks the device for one over the state socket ({t:"srcget"} ->
# {t:"src",entry,files}) and runs it. Two assertions:
#   1. with QOREJS_SERVE_SOURCE set, `--remote-state host:port` (no document)
#      renders the device's own app — run from a directory that has no copy of it;
#   2. without it, the client fails with the device's refusal rather than hanging.
set -u
cd "$(dirname "$0")"
BIN_REL="${QOREJS_BIN:-../../build/qorejs}"
BIN=$(cd "$(dirname "$BIN_REL")" && pwd)/$(basename "$BIN_REL")
DEVICE=$(cd ../../examples/device && pwd)/device.qml

app_dir=$(mktemp -d)
srv_log=$(mktemp)
srv_pid=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$app_dir" "$srv_log"; }
trap cleanup EXIT

# The served document: headless, proves the proxy is live, exits 0.
cat >"$app_dir/app.qml" <<'QMLEOF'
import QtQml
import Device

// The proxy is a TYPE (named after the device's objectName), so instantiate it.
QtObject {
    property SystemInfo dev: SystemInfo {}
    property Timer t: Timer {
        interval: 300; running: true
        onTriggered: {
            console.log("SOURCE_APP model=" + dev.model)
            Qt.exit(dev.model ? 0 : 1)
        }
    }
}
QMLEOF

wait_port() {
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }
}

# --- 1: device serves its app --------------------------------------------------
: >"$srv_log"
QOREJS_SERVE_SOURCE="$app_dir" "$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
wait_port

# Run from / so nothing local could satisfy the import or the document.
out=$(cd / && QOREJS_CONNECT_TIMEOUT=5000 "$BIN" --remote-state "127.0.0.1:$port" 2>&1)
rc=$?
printf '%s' "$out" | grep -q 'SOURCE_APP model=' || {
    echo "FAIL: device-served app did not run"; echo "$out"; cat "$srv_log"; exit 1; }
[ "$rc" -eq 0 ] || { echo "FAIL: device-served app exited $rc"; echo "$out"; exit 1; }
echo "ok: client with no document runs the device's app"

kill "$srv_pid" 2>/dev/null; srv_pid=""

# --- 2: refusal when the device was not told to serve source -------------------
: >"$srv_log"
"$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
wait_port

out=$(cd / && QOREJS_CONNECT_TIMEOUT=5000 "$BIN" --remote-state "127.0.0.1:$port" 2>&1)
rc=$?
[ "$rc" -ne 0 ] || { echo "FAIL: expected a refusal, got exit 0"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'source serving not enabled' || {
    echo "FAIL: refusal not reported"; echo "$out"; exit 1; }
echo "ok: a device that was not told to serve source refuses"

echo "OK"
