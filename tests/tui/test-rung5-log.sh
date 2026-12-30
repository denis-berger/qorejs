#!/usr/bin/env bash
# requires: httpserver
# The log of a device arrives with its state (plans/009-tui-remote.md §6.4): rung5-log.qml gets a
# record, rung5-log-quiet.qml only warnings. What the host itself says is not sent.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# 1) a device record reaches the client's Log
out=$("$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-log.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 LOG OK' || { echo "FAIL: log channel"; echo "$out"; exit 1; }

# 2) the client's subscription narrows what the device ships
q=$(QOREJS_REMOTE_LOG=wrn "$BIN" --remote-state "127.0.0.1:$port" \
        fixtures/rung5-log-quiet.qml 2>&1)
printf '%s' "$q" | grep -q 'RUNG5 LOGFILTER OK' || { echo "FAIL: logfilter"; echo "$q"; exit 1; }

# (the server's own narration must not be shipped — asserted inside
#  rung5-log.qml, which sees every injected record)
echo "OK"
