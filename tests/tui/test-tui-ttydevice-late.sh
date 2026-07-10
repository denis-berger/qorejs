#!/usr/bin/env bash
# ttyDevice post-start rejection: setting the construction-time ttyDevice
# property after the Screen has started must warn and leave the property null
# (no swap, no crash). Uses QOREJS_TTY=buffer so initTerminal completes and the
# m_initDone guard is armed. See fixtures/tui-ttydevice-late.qml.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(QOREJS_TTY=buffer "$BIN" fixtures/tui-ttydevice-late.qml 2>&1)

printf '%s' "$out" | grep -q 'TTYDEVICE_LATE_REJECTED'   || { echo "FAIL: ttyDevice not rejected"; echo "--- output ---"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'ttyDevice cannot be changed' || { echo "FAIL: expected qWarning missing"; echo "--- output ---"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'FAIL'                       && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$out"; exit 1; }

echo "OK"
