#!/usr/bin/env bash
# Destroying a FOCUSED item must not leave the screen holding a dangling
# m_focusedItem — the next key dispatch would dereference freed memory. This is
# the teardown path every dynamically created modal takes. Headless (no PTY).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/focus-destroy.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc (crash?)"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'FOCUS_DESTROY_OK' || {
    echo "FAIL: FOCUS_DESTROY_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
