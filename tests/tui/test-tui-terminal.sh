#!/usr/bin/env bash
# Headless cover for the Terminal widget + VtParser (plan: rtt-terminal rework).
# Drives terminal-vt-check.js under QOREJS_TTY=buffer: asserts SGR colour
# (16/truecolor/256), attributes, CR, autowrap, scrollback, LF-newline, and the
# raw key-passthrough path (printable / Enter / Backspace / arrow / Ctrl-C).
# No terminal, no device, no hardware.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if [[ ! -f "$(cd "$(dirname "$BIN")" && pwd)/qml/Tui/qmldir" ]]; then
    echo "SKIP: Tui module not built"
    exit 0
fi

out=$(QOREJS_TTY=buffer "$BIN" terminal-vt-check.js 2>&1); rc=$?
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
if [[ $rc -ne 0 ]]; then
    echo "FAIL: exited $rc"; echo "--- output ---"; echo "$clean"; exit 1
fi
printf '%s' "$clean" | grep -q 'TERMINAL-VT-OK' || {
    echo "FAIL: TERMINAL-VT-OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "test-tui-terminal: all pass"
