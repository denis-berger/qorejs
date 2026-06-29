#!/usr/bin/env bash
# Styled spans: Label.spans + List.highlightRanges emit per-character SGR
# overlays (bold + highlight color) over the row's base style. Driven on a pty
# (raw ANSI), since inspect() exposes only text, not color.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# Force truecolor so highlight fg lands as 38;2;R;G;B (deterministic to grep).
out=$(COLORTERM=truecolor TERM=xterm-256color \
        script -qc "$BIN fixtures/tui-styled-text.qml" /dev/null 2>&1)

fail() { echo "FAIL: $1"; echo "--- output ---"; printf '%s' "$out" | cat -v | head -40; exit 1; }

# Label "cd" → bold red overlay.
printf '%s' "$out" | grep -q '1;38;2;255;0;0m' || fail "Label span (bold red) not emitted"
# List matched chars → bold blue overlay.
printf '%s' "$out" | grep -q '1;38;2;0;0;255m' || fail "List highlight (bold blue) not emitted"
# Base green still present (overlay didn't swallow the whole row).
printf '%s' "$out" | grep -q '38;2;0;255;0m'   || fail "base green missing"

echo "OK"
