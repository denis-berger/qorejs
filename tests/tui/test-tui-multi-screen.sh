#!/usr/bin/env bash
# fixtures/multi-screen.qml: two Screens in one process (plans/011-tui-terminal-abstraction.md §6).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/multi-screen.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'MULTI_SCREEN_OK' || {
    echo "FAIL: MULTI_SCREEN_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
