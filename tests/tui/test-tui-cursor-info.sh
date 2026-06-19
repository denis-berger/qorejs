#!/usr/bin/env bash
# v0.11 Step C: settable cursorInfo from QML.  Verifies that an Item with
# cursorScreenCol/cursorScreenRow/cursorShape set drives the hardware cursor output.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(COLORTERM=truecolor script -qc "$BIN fixtures/tui-cursor-info.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'CURSOR_OK' || { echo "FAIL: CURSOR_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
