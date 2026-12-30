#!/usr/bin/env bash
# fixtures/tui-ttydevice-late.qml: ttyDevice cannot be set later.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(QOREJS_TTY=buffer "$BIN" fixtures/tui-ttydevice-late.qml 2>&1)

printf '%s' "$out" | grep -q 'TTYDEVICE_LATE_REJECTED'   || { echo "FAIL: ttyDevice not rejected"; echo "--- output ---"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'ttyDevice cannot be changed' || { echo "FAIL: expected qWarning missing"; echo "--- output ---"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'FAIL'                       && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$out"; exit 1; }

echo "OK"
