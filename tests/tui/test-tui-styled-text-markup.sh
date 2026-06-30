#!/usr/bin/env bash
# Layer 2: Label.markup compiles BBCode → text+spans. Bold-red "cd" over a green
# base emits the same SGR as hand-written spans; `[[` escapes and unknown tags
# render literally; row-1 tags are fully stripped. Driven on a pty (raw ANSI),
# since inspect() exposes only text, not color.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# Force truecolor so markup's fg override lands as 38;2;R;G;B (deterministic).
out=$(COLORTERM=truecolor TERM=xterm-256color \
        script -qc "$BIN fixtures/tui-styled-text-markup.qml" /dev/null 2>&1)

fail() { echo "FAIL: $1"; echo "--- output ---"; printf '%s' "$out" | cat -v | head -40; exit 1; }

# "cd" → bold red overlay (the [fg=#FF0000][b] tags compiled to a span).
printf '%s' "$out" | grep -q '1;38;2;255;0;0m' || fail "markup bold-red not emitted"
# Base green still present (overlay didn't swallow the whole row).
printf '%s' "$out" | grep -q '38;2;0;255;0m'    || fail "base green missing"
# `[[` ⇒ literal "[": row 2 renders "[b]lit" verbatim (no bold attribute leak).
printf '%s' "$out" | grep -Fq '[b]lit'         || fail "[[ escape did not render literally"
# Unknown tags pass through: row 3 renders "[unk]x[/unk]" verbatim.
printf '%s' "$out" | grep -Fq '[unk]x[/unk]'   || fail "unknown tag not passed through"
# Row 1's tags stripped — no literal "[fg" leaks into the rendered text.
if printf '%s' "$out" | grep -Fq '[fg'; then fail "markup tag leaked into text"; fi

echo "OK"
