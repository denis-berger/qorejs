#!/usr/bin/env bash
# Byte-level pin of the !m_diffEnabled branch of present()'s force rule
# (Slice B): with diffEnabled=false, a post-mutate frame is still a FULL emit,
# never a sparse diff. Drives a Screen headless via BufferAnsiTty; fixture
# signals pass/fail via its exit code.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/terminal-nodiff.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: terminal-nodiff (rc=$rc)"; echo "--- output ---"; echo "$out"; exit 1
fi
echo "OK"
