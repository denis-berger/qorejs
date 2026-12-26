#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — reconnect RESUME (the same-hash half of §10.14).
#
# test-rung5-guard.sh proves a reconnect onto a CHANGED interface is refused;
# both paths run through Remote._checkIface, so without this test "refuses a
# changed device" is indistinguishable from "refuses every reconnect". Here the
# device restarts unchanged on the same port and the client must come back:
# link live again, and state MOVING again (not merely `connected`).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
CLIENT="--remote-state"
DEVICE="../../examples/device/device.qml"
SERVE="--serve-state"

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT

wait_port() {   # <log> <pid> -> echoes the bound port
    local log="$1" pid="$2" port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$log"; exit 1; }
    echo "$port"
}

# --- device, run 1 (ephemeral port) ---
log1="$tmpd/run1.log"
"$BIN" "$SERVE" "$DEVICE" 127.0.0.1:0 >"$log1" 2>&1 &
pid1=$!; pids="$pids $pid1"
port=$(wait_port "$log1" "$pid1")

cerr="$tmpd/client.err"
"$BIN" "$CLIENT" "127.0.0.1:$port" fixtures/rung5-reconnect.qml 2>"$cerr" &
cli=$!; pids="$pids $cli"
sleep 2                          # let state stream so the fixture arms

# --- same device, run 2, same port ---
kill "$pid1" 2>/dev/null; wait "$pid1" 2>/dev/null
log2="$tmpd/run2.log"
"$BIN" "$SERVE" "$DEVICE" "127.0.0.1:$port" >"$log2" 2>&1 &
pid2=$!; pids="$pids $pid2"
wait_port "$log2" "$pid2" >/dev/null

wait "$cli" 2>/dev/null
status=$?

grep -q 'RUNG5_RECONNECT_OK' "$cerr" || { echo "FAIL: reconnect did not resume"; cat "$cerr"; exit 1; }
[ "$status" -eq 0 ] || { echo "FAIL: client exited $status"; cat "$cerr"; exit 1; }
# The restarted device must have taken the client as a normal new session.
grep -qE 'peer [0-9]+ connected' "$log2" || { echo "FAIL: device saw no reconnect"; cat "$log2"; exit 1; }

echo "OK"
