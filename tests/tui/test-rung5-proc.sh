#!/usr/bin/env bash
# requires: httpserver
# examples/device/proc-device.qml: real values, one that is missing in a virtual machine, and
# methods with `_`, which must not be published.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/proc-device.qml"

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT

log="$tmpd/serve.log"
"$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$log" 2>&1 &
pid=$!; pids="$pids $pid"

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$log"; exit 1; }

# No method with `_`: the list is what a client may call, and `_readText(path)` reads any file.
iface=$(grep 'interface:' "$log")
printf '%s' "$iface" | grep -q '"memAvailableKb"' || { echo "FAIL: vitals not published"; echo "$iface"; exit 1; }
printf '%s' "$iface" | grep -q '"refresh"'        || { echo "FAIL: public method missing"; echo "$iface"; exit 1; }
printf '%s' "$iface" | grep -q '_readText\|_poll\|_zone\|_tick' \
    && { echo "FAIL: an internal member reached the wire"; echo "$iface"; exit 1; }

# The round trip: real readings stream and render (buffer TTY, no PTY).
out=$(QOREJS_TTY=buffer "$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-proc.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5_PROC_OK' \
    || { echo "FAIL: real device state did not render"; echo "$out"; echo "--- server:"; cat "$log"; exit 1; }

# And the example dashboard itself comes up against it.
elog="$tmpd/app.log"
QOREJS_TTY=buffer "$BIN" --remote-state "127.0.0.1:$port" ../../examples/device/proc-app.qml \
    >"$elog" 2>&1 &
ex=$!; pids="$pids $ex"
sleep 2
kill -0 "$ex" 2>/dev/null || { echo "FAIL: proc-app.qml exited early"; cat "$elog"; exit 1; }
grep -qi 'error\|is not a function\|undefined is not' "$elog" \
    && { echo "FAIL: proc-app.qml reported an error"; cat "$elog"; exit 1; }
kill "$ex" 2>/dev/null

echo "OK"
