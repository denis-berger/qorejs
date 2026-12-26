#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — end-to-end name-collision handling (plans/009-tui-remote.md
# §6.2, "one name space"). A QML object holds ONE member per name, so a device
# member can take the name a generated setter wanted, and a parameter can be
# named after a keyword or after the synthesized fallback.
#
# The stake: dropping a member degrades one binding, while EMITTING a duplicate
# or a keyword fails to compile the module — and no module means no types, so
# the whole document dies. tests/test-device-codegen.js checks the emitted
# STRING; this checks the generated module actually loads and behaves against a
# live device, plus that the drop is recorded where an operator will find it.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT

log="$tmpd/serve.log"
"$BIN" --serve-state fixtures/device-hostile.qml 127.0.0.1:0 >"$log" 2>&1 &
pid=$!; pids="$pids $pid"

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$log"; exit 1; }

# QOREJS_PROXY_DUMP keeps the generated sources so the collision decisions can
# be inspected — the same knob an operator uses to see WHICH member vanished.
dump="$tmpd/gen"
out=$(QOREJS_PROXY_DUMP="$dump" "$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-hostile.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 HOSTILE ALL PASS' \
    || { echo "FAIL: hostile-name behavior"; echo "$out"; exit 1; }

gen="$dump/Device/Hostile.qml"
[ -f "$gen" ] || { echo "FAIL: no generated source at $gen"; ls -R "$dump"; exit 1; }

# The dropped setter is recorded IN the source (not thrown): the proxy is still
# usable and the operator needs to see what happened to the name.
grep -q 'setLedOn() not generated' "$gen" \
    || { echo "FAIL: the dropped setter was not recorded"; cat "$gen"; exit 1; }
# The device's own method kept the name.
grep -q 'function setLedOn(v) { return Remote.call' "$gen" \
    || { echo "FAIL: the device method lost the name"; cat "$gen"; exit 1; }
# Parameters were rewritten AND uniquified — a duplicate parameter name is a
# syntax error, which would have taken the whole module down.
grep -q 'signal fired(string a0, int a0_)' "$gen" \
    || { echo "FAIL: signal params not rewritten/uniquified"; cat "$gen"; exit 1; }
grep -q 'function join(a0, a0_)' "$gen" \
    || { echo "FAIL: method params not rewritten/uniquified"; cat "$gen"; exit 1; }
# The underscore convention is a DEVICE-side filter: those never reach codegen.
grep -q '_hidden\|_tick' "$gen" && { echo "FAIL: an internal member reached the proxy"; cat "$gen"; exit 1; }

echo "OK"
