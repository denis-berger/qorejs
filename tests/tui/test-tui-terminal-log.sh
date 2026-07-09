#!/usr/bin/env bash
# Byte-level pin of TuiTerminal::log() (the verbatim reproduction of the old
# InlineRegion::log byte stream, Slice B): region-top CUP + ED, LF->CR+LF,
# trailing SGR-reset + cursor-hide. Driven via BufferAnsiTty; fixture signals
# pass/fail via its exit code (InlineRegion routes console.* into scrollback).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/terminal-log.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: terminal-log (rc=$rc)"; echo "--- output ---"; echo "$out"; exit 1
fi
echo "OK"
