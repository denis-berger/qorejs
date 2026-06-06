#!/usr/bin/env bash
# v0.11 step 3: pure-QML port of the ✓-ready widget set (Checkbox/Progress/
# Spinner/List/Table/Stack) on the Tui core. Verifies each QML widget renders
# byte-identically to its C++ twin, and Stack's visibility behavior. Uses
# script(1) for a PTY; the fixture writes results to stderr.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui_qml_widgets2.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'QMLWIDGETS2_OK' || { echo "FAIL: QMLWIDGETS2_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'            && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
