#!/usr/bin/env bash
# Byte-level pin of TuiTerminal::present() force rule on InlineBottom (Slice B
# of plans/011-tui-terminal-abstraction.md). Drives an InlineRegion headless via
# BufferAnsiTty (QOREJS_TTY=buffer) and asserts the captured wire bytes:
# first frame FULL (ED erase), 1-cell mutate -> DIFF (no erase), ttyResize ->
# FULL again. The fixture signals pass/fail via its exit code (InlineRegion
# routes console.* into the scrollback, so a marker would not reach fd 2).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/terminal-diff.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: terminal-diff (rc=$rc)"; echo "--- output ---"; echo "$out"; exit 1
fi

# fd 1 must be empty: BufferAnsiTty captures renders, never writes the wire.
: > /tmp/qorejs-terminal-diff.f1
QOREJS_TTY=buffer "$BIN" "$FIXTURE" >/tmp/qorejs-terminal-diff.f1 2>/dev/null
if [[ -s /tmp/qorejs-terminal-diff.f1 ]]; then
    echo "FAIL: fd 1 non-empty (BufferAnsiTty should capture, not write)"; exit 1
fi
rm -f /tmp/qorejs-terminal-diff.f1
echo "OK"
