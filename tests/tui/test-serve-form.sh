#!/usr/bin/env bash
# requires: httpserver
# Input over the screen seam, end to end: serve examples/tui/remote-form.qml and
# drive it with a scripted ws peer that types, sends a readline chord (Ctrl-W),
# Tabs through the focus ring and presses a button — asserting each step in the
# ANSI that comes back. The other serve tests prove a FRAME arrives; this proves
# keystrokes, chords and focus movement round-trip.
# Doubles as the example's coverage (a Screen document cannot run under
# tests/test-examples.js, which drives .js examples through QProcess).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" --serve ../../examples/tui/remote-form.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

out=$("$BIN" fixtures/serve-form-client.js "$port" 2>&1)
rc=$?

printf '%s' "$out" | grep -q 'FORM_OK'   || { echo "FAIL: input round trip"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'CLIENT_OK' || { echo "FAIL: session did not tear down"; echo "$out"; exit 1; }
[ "$rc" -eq 0 ] || { echo "FAIL: client exited $rc"; echo "$out"; exit 1; }

# The host must still be up for the next client (a served Esc ends one session).
kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: host died with the session"; cat "$srv_log"; exit 1; }

echo "OK"
