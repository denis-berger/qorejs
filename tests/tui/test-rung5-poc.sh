#!/usr/bin/env bash
# requires: httpserver
# End-to-end test for the rung-5 device-state seam POC (plans/009-tui-remote.md §6).
# Launches the headless --serve-state host (real device.qml exposed over one
# Qore.HttpServer WebSocket) on an ephemeral loopback port, then runs two client
# documents through --remote-state, which codegens the Device proxy module
# from the device's InterfaceDesc before loading them:
#   1. rung5-check.qml (headless) — proves the four seam mechanics: property
#      streaming, method-call Promise, signal -> onXyz, two-way write.
#   2. rung5-tui.qml (QOREJS_TTY=buffer) — proves a real Tui Screen renders the
#      streamed remote state.
# See examples/device/ for the runnable demo (README there).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
CLIENT="--remote-state"
DEVICE="../../examples/device/device.qml"
SERVE="--serve-state"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" "$SERVE" "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

# Wait (up to ~3s) for the "serving ... on 127.0.0.1:<port>" announcement.
port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# 1) headless seam mechanics
out=$("$BIN" "$CLIENT" "127.0.0.1:$port" rung5-check.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 ALL PASS' || { echo "FAIL: seam mechanics"; echo "$out"; exit 1; }

# 2) Tui render of remote state (buffer TTY, no PTY)
tui=$(QOREJS_TTY=buffer "$BIN" "$CLIENT" "127.0.0.1:$port" fixtures/rung5-tui.qml 2>&1)
printf '%s' "$tui" | grep -q 'RUNG5_TUI_OK' || { echo "FAIL: Tui render"; echo "$tui"; exit 1; }

# 3) the negative shape: rejected call, no setter for a readonly property, the
#    non-streamable property absent from the generated type.
neg=$("$BIN" "$CLIENT" "127.0.0.1:$port" fixtures/rung5-negative.qml 2>&1)
printf '%s' "$neg" | grep -q 'RUNG5 NEGATIVE ALL PASS' || { echo "FAIL: negative shape"; echo "$neg"; exit 1; }

echo "OK"
