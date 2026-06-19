#!/usr/bin/env bash
# v0.11 Step B: QML widgets pick up theme colors.  Verifies that a TuiQml
# Label emits the same nord base fg SGR as a C++ Label under a shared Theme.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(COLORTERM=truecolor script -qc "$BIN fixtures/tui-qml-themed.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'THEMED_OK' || { echo "FAIL: THEMED_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
