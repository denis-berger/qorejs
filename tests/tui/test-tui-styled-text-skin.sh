#!/usr/bin/env bash
# fixtures/tui-styled-text-skin.qml, which prints STYLED_SKIN_OK.
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(COLORTERM=truecolor script -qc "$BIN fixtures/tui-styled-text-skin.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'STYLED_SKIN_OK' || { echo "FAIL: STYLED_SKIN_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL' && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
