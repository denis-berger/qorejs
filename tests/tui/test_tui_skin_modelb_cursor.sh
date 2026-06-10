#!/usr/bin/env bash
# Model B (v0.11 Tier-2): a SKINNED Input/TextEdit still drives the hardware
# cursor.  The host's cursorInfo() must offset by the internal appearance
# child's rect in the delegate path — verified via the emitted CUP column +
# DECSCUSR shape (read from lastOutputString() inside the fixture).  PTY.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/skin_modelb_cursor.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9; ]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'SKIN_CURSOR_OK' || { echo "FAIL: SKIN_CURSOR_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'SKIN_CURSOR FAIL' && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
