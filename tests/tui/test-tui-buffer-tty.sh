#!/usr/bin/env bash
# BufferAnsiTty (plan 011-tui-terminal-abstraction.md §2.1): the in-process test
# double lets a QML fixture script keystrokes/resizes and read captured frames
# headless — no PTY. Selected by QOREJS_TTY=buffer. This proves both directions:
#   - input:  ttySendInput("x") → dataReceived → KeyParser → scene (lastKey)
#   - output: doRender           → tty->write    → ttyCapturedOutput()
# AND that BufferAnsiTty never touches fd 1 (it captures, not writes the wire),
# so the rendered bytes stay out of the process stdout.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/buffer-tty-smoke.qml"

run() {
    QOREJS_TTY=buffer "$BIN" "$FIXTURE" "$@"
}

# Marker check (fd 2 carries the console.error marker; capture both).
out=$(run 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'BUFFER_TTY_OK' || {
    echo "FAIL: BUFFER_TTY_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

# fd 1 must be empty: BufferAnsiTty captures writes, never hits the wire.
: > /tmp/qorejs-buffer-tty.f1
run >/tmp/qorejs-buffer-tty.f1 2>/dev/null
if [[ -s /tmp/qorejs-buffer-tty.f1 ]]; then
    echo "FAIL: fd 1 non-empty (BufferAnsiTty should capture, not write)"
    echo "--- fd 1 ---"; cat /tmp/qorejs-buffer-tty.f1; exit 1
fi
rm -f /tmp/qorejs-buffer-tty.f1

echo "OK"
