#!/usr/bin/env bash
# Byte-level pin of the cursor path in present() (moved out of the old
# appendCursorSequence in Slice B): focused text widget -> "\x1b[?25h",
# hardwareCursor off -> "\x1b[?25l". Driven via BufferAnsiTty; fixture signals
# pass/fail via its exit code.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/terminal-cursor.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: terminal-cursor (rc=$rc)"; echo "--- output ---"; echo "$out"; exit 1
fi
echo "OK"
