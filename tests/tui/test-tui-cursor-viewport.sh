#!/usr/bin/env bash
# Synthetic cursor inside a clipping viewport (ScrollView).
# The hardware cursor is suppressed (virtual surface); the widget must paint
# its own cursor cell (underline/reverse attrs) via modifyAttrs.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-cursor-viewport.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\[[?]*[0-9; ]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'CURSOR_VIEWPORT_OK' || { echo "FAIL: CURSOR_VIEWPORT_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'             && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
