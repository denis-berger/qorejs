#!/usr/bin/env bash
# Tui.alignSelf: "center" centers a child within its parent.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-align-self.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'ALIGN_SELF_OK' || { echo "FAIL: ALIGN_SELF_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'           && { echo "FAIL: assertion failed"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
