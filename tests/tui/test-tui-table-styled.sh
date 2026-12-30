#!/usr/bin/env bash
# fixtures/tui-table-styled.qml, on a real terminal, as inspect() has no colours.
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

# Force truecolor so cell fg lands as 38;2;R;G;B (deterministic to grep).
out=$(COLORTERM=truecolor TERM=xterm-256color \
        script -qc "$BIN fixtures/tui-table-styled.qml" /dev/null 2>&1)

fail() { echo "FAIL: $1"; echo "--- output ---"; printf '%s' "$out" | cat -v | head -40; exit 1; }

# Green "UP" cell (0x00FF00 -> 0;255;0).
printf '%s' "$out" | grep -q '38;2;0;255;0m' || fail "green UP cell color not emitted"
# Red "DOWN" cell (0xFF0000 -> 255;0;0).
printf '%s' "$out" | grep -q '38;2;255;0;0m' || fail "red DOWN cell color not emitted"
# Cell text still renders.
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
printf '%s' "$clean" | grep -q 'router1' || fail "plain cell text missing"
printf '%s' "$clean" | grep -q 'DOWN'    || fail "styled cell text missing"

echo "OK"
