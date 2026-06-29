#!/usr/bin/env bash
# TuiQml default-skin parity with the C++ perf skin: Label.spans +
# List.highlightRanges render the same per-character SGR overlays as
# test-tui-styled-text.sh. The fixture (under a DefaultSkin) asserts the SGR
# via lastOutputString() and prints STYLED_SKIN_OK / FAIL; we just gate on that.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(COLORTERM=truecolor script -qc "$BIN fixtures/tui-styled-text-skin.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'STYLED_SKIN_OK' || { echo "FAIL: STYLED_SKIN_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL' && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
