#!/usr/bin/env bash
# requires: httpserver
# The hierarchical CLI (lib/cli.js) over a REMOTE device — the composition test
# for examples/device/cli-app.qml.
#
# Why it is worth a test rather than just an example: nothing was written to
# make these two features fit. cli.qobject reflects a schema off any object with
# Q_PROPERTYs and NOTIFY signals (repl.schemaOf), and a codegen'd proxy is one —
# so the whole shell works against a device across the network. The one seam
# that DOES need care is the write path (a proxy property assignment stays
# client-side; the generated setter is what sends the frame), which is exactly
# what the fixture asserts.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"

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

# 1) the model: print / set / readonly refusal / custom verb, dispatched
#    programmatically (no terminal needed).
out=$("$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-cli.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 CLI ALL PASS' \
    || { echo "FAIL: cli over the remote device"; echo "$out"; exit 1; }

# 2) smoke-test the interactive example itself (same model, Tui line front-end):
#    it must come up against a live device and stay up. A buffer TTY stands in
#    for the terminal cli.runTui wants.
elog="$tmpd/example.log"
QOREJS_TTY=buffer "$BIN" --remote-state "127.0.0.1:$port" ../../examples/device/cli-app.qml \
    >"$elog" 2>&1 &
ex=$!; pids="$pids $ex"
sleep 2
kill -0 "$ex" 2>/dev/null || { echo "FAIL: cli-app.qml exited early"; cat "$elog"; exit 1; }
grep -qi 'error\|cannot\|is not a function\|undefined is not' "$elog" \
    && { echo "FAIL: cli-app.qml reported an error"; cat "$elog"; exit 1; }
kill "$ex" 2>/dev/null

echo "OK"
