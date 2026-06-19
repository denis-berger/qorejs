#!/usr/bin/env bash
# Resetting Tui.margins to 0 must clear the Yoga margin and re-layout.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-margin-zero.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'MARGIN_ZERO_OK' || { echo "FAIL: MARGIN_ZERO_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'           && { echo "FAIL: assertion failed";       echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
