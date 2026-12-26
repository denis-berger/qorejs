#!/usr/bin/env bash
# Viewport primitive: clipping + scrollY offset.
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(script -qc "$BIN fixtures/tui-viewport.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'VIEWPORT_OK' || { echo "FAIL: VIEWPORT_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'       && { echo "FAIL: assertion failed"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
