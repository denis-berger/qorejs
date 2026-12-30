#!/usr/bin/env bash
# fixtures/tui-theme.qml, on a real terminal with all colours (COLORTERM=truecolor).
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(COLORTERM=truecolor script -qc "$BIN fixtures/tui-theme.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'THEME_OK' || { echo "FAIL: THEME_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
