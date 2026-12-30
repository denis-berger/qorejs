#!/usr/bin/env bash
# fixtures/terminal-diff.qml; its exit code is the result.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
FIXTURE="fixtures/terminal-diff.qml"

out=$(QOREJS_TTY=buffer "$BIN" "$FIXTURE" 2>&1); rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: terminal-diff (rc=$rc)"; echo "--- output ---"; echo "$out"; exit 1
fi

# fd 1 must be empty: BufferAnsiTty captures renders, never writes the wire.
fd1=$(mktemp); trap 'rm -f "$fd1"' EXIT
QOREJS_TTY=buffer "$BIN" "$FIXTURE" >"$fd1" 2>/dev/null
if [[ -s "$fd1" ]]; then
    echo "FAIL: fd 1 non-empty (BufferAnsiTty should capture, not write)"; exit 1
fi
echo "OK"
