#!/usr/bin/env bash
# fixtures/terminal-cursor.qml; its exit code is the result.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/terminal-cursor.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: terminal-cursor (rc=$rc)"; echo "--- output ---"; echo "$out"; exit 1
fi
echo "OK"
