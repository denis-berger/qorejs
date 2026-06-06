#!/usr/bin/env bash
# v0.11 glyph layer: Theme glyph roles (border/button/toggle/scrollbar/marker)
# + the unicode:false ASCII fallback. Asserts each preset's chars land in the
# rendered char grid (root.inspect()). Uses script(1) for a PTY (Screen needs
# a TTY); fixture prints GLYPH_OK on success.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# The fixture forces `unicode: true`, so the UTF-8 glyphs it asserts on must have
# a wcwidth (charWidth) of 1 — which requires a UTF-8 process locale. Under a
# C/POSIX locale wcwidth() returns -1 and putString() substitutes '?', so pick a
# UTF-8 locale (skip if the host has none) rather than depending on the caller's.
UTF8_LOCALE=$(locale -a 2>/dev/null | grep -iE 'C\.utf-?8|en_US\.utf-?8' | head -n1)
if [ -z "$UTF8_LOCALE" ]; then
    echo "SKIP: no UTF-8 locale available"
    exit 0
fi

out=$(COLORTERM=truecolor LC_ALL="$UTF8_LOCALE" script -qc "$BIN fixtures/tui_glyphs.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'GLYPH_OK' || { echo "FAIL: GLYPH_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
