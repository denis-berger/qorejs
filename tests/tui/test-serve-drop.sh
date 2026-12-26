#!/usr/bin/env bash
# requires: network
# --serve teardown via client disconnect (the dual of the 'q'/done path in
# test-serve-remote-ui.sh): a peer connects, renders, then hard-drops the socket.
# The host must tear that session down via Screen.closed and STAY UP for the next
# client ("session ended (client gone)").
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" --serve fixtures/serve-app.qml tcp://127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

out=$("$BIN" fixtures/serve-client-drop.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_DROPPING' || { echo "FAIL: client never rendered/dropped"; echo "$out"; exit 1; }

# Give the host a beat to observe the disconnect.
for _ in $(seq 1 40); do
    grep -q 'client gone' "$srv_log" && break
    sleep 0.05
done
grep -q 'session ended (client gone)' "$srv_log" || { echo "FAIL: host did not tear down on disconnect"; cat "$srv_log"; exit 1; }
# Host must still be alive, waiting for the next client.
kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: host exited instead of resuming"; exit 1; }

echo "OK"
