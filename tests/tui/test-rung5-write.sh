#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — what the WRITING client ends up with (review finding R1-4,
# plans/030-global-review.md). The device does not echo an accepted write back
# to its writer; it must still tell the writer about everything else the write
# caused: derived properties, and a value the device clamped, rounded or refused.
#   1. on the wire (fixtures/rung5-write.js), with a second peer watching;
#   2. through the generated proxies (fixtures/rung5-write.qml), which show the
#      client's own write at once.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

tmpd=$(mktemp -d); pid=""
cleanup() { [ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -rf "$tmpd"; }
trap cleanup EXIT

log="$tmpd/serve.log"
"$BIN" --serve-state fixtures/device-write.qml 127.0.0.1:0 >"$log" 2>&1 &
pid=$!
port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/^serving .* on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$log"; exit 1; }

rc=0
out=$("$BIN" fixtures/rung5-write.js "127.0.0.1:$port" 2>&1) || rc=1
echo "$out"
printf '%s' "$out" | grep -q 'RUNG5 WRITE ALL PASS' || rc=1
out=$("$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-write.qml 2>&1) || rc=1
echo "$out"
printf '%s' "$out" | grep -q 'RUNG5 WRITE QML ALL PASS' || rc=1
[ $rc -eq 0 ] || { echo "FAIL"; cat "$log"; exit 1; }
echo "OK"
