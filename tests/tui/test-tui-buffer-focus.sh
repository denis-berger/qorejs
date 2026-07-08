#!/usr/bin/env bash
# Headless focus navigation via BufferAnsiTty: a scripted Tab moves activeFocus
# between Buttons — no PTY. Mirrors test-tui-buffer-tty.sh (QOREJS_TTY=buffer,
# grep the fd-2 marker, fd 1 stays empty).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/buffer-focus.qml"

run() { QOREJS_TTY=buffer "$BIN" "$FIXTURE" "$@"; }

out=$(run 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'BUFFER_FOCUS_OK' || {
    echo "FAIL: BUFFER_FOCUS_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
