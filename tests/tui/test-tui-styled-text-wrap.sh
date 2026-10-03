#!/usr/bin/env bash
# Label.spans under wrap: true — span offsets (into the whole text) are rebased
# onto each wrapped line: across a soft break, after a '\n', and inside a
# hard-broken word. Driven on a pty (raw ANSI), since inspect() exposes only
# text, not color.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# Force truecolor so span fg lands as 38;2;R;G;B (deterministic to grep).
out=$(COLORTERM=truecolor TERM=xterm-256color \
        script -qc "$BIN fixtures/tui-styled-text-wrap.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

fail() { echo "FAIL: $1"; echo "--- output ---"; printf '%s' "$out" | cat -v | head -40; exit 1; }

printf '%s' "$clean" | grep -q 'FAIL' && fail "fixture assertion"
printf '%s' "$clean" | grep -q 'STYLED_WRAP_OK' || fail "STYLED_WRAP_OK missing"

# Each colored run is exactly the span's slice of that line.
printf '%s' "$out" | grep -q '38;2;255;0;0mbb'  || fail "w1 line 1: red 'bb' not emitted"
printf '%s' "$out" | grep -q '38;2;255;0;0mc[^c]' || fail "w1 line 2: red run is not exactly 'c'"
printf '%s' "$out" | grep -q '38;2;0;0;255mzz'  || fail "w2: blue 'zz' after newline + double space"
printf '%s' "$out" | grep -q '38;2;255;0;255mfg[^h]' || fail "w3: magenta run is not exactly 'fg'"

echo "OK"
