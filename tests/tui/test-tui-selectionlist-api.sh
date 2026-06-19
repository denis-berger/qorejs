#!/usr/bin/env bash
# SelectionList programmatic API: toggle/isSelected, selectAll/clearSelection,
# model-shrink dropping out-of-range selection + clamping the cursor. Headless.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-selectionlist-api.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'SELLIST_API_OK' || { echo "FAIL: SELLIST_API_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'            && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
