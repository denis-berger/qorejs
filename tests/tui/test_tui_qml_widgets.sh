#!/usr/bin/env bash
# v0.10 experiment: pure-QML widget set (TuiQml) built on the Tui core.
# Verifies QML Label/Vbox/Hbox/Button render, and that a QML Label produces
# the same cells as the C++ Label. Uses script(1) for a PTY; the fixture
# writes results to stderr so the alt-screen frame is not corrupted.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui_qml_widgets.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'QMLWIDGETS_OK' || { echo "FAIL: QMLWIDGETS_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'           && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
