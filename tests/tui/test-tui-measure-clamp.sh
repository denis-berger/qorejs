#!/usr/bin/env bash
# Measure-clamp regression: scroll/clip widgets must honor the layout's offered
# extent on BOTH axes (a measure func must respect Yoga's AtMost mode), so they
# scroll/clip internally instead of overflowing and pushing siblings off-screen.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$("$BIN" fixtures/tui-measure-clamp.qml 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'MEASURE_CLAMP_OK' || {
    echo "FAIL: MEASURE_CLAMP_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL' && {
    echo "FAIL: assertion failed"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
