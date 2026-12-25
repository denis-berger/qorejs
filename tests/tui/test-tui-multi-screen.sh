#!/usr/bin/env bash
# §6 (plans/011-tui-terminal-abstraction.md): s_active singleton -> registry.
# Two Screens now coexist on one event loop. Under QOREJS_TTY=buffer both roots
# select a BufferAnsiTty (ownsControllingTerminal()==false), so the relaxed
# one-controlling-terminal-per-process guard admits the second instead of
# throwing. Proves: second Screen constructs, both render into independent
# captured buffers, and input to A does not leak to B. Marker on fd 2.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/multi-screen.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'MULTI_SCREEN_OK' || {
    echo "FAIL: MULTI_SCREEN_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
