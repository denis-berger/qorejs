#!/usr/bin/env bash
# fixtures/placement-flip.qml; `tui.open()` at the prompt needs it
# (plans/done/019-tui-from-repl.md).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/placement-flip.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'PLACEMENT_OK' || {
    echo "FAIL: PLACEMENT_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
