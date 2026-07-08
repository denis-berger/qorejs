#!/usr/bin/env bash
# Headless text entry via BufferAnsiTty: scripted printable keys land in a
# focused Input — no PTY. Mirrors test-tui-buffer-tty.sh.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/buffer-input.qml"

run() { QOREJS_TTY=buffer "$BIN" "$FIXTURE" "$@"; }

out=$(run 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'BUFFER_INPUT_OK' || {
    echo "FAIL: BUFFER_INPUT_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
