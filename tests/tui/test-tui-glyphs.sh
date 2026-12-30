#!/usr/bin/env bash
# fixtures/tui-glyphs.qml, on a real terminal.
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

# These characters need a UTF-8 locale, whatever the caller has: in C they are '?'.
UTF8_LOCALE=$(locale -a 2>/dev/null | grep -iE 'C\.utf-?8|en_US\.utf-?8' | head -n1)
if [ -z "$UTF8_LOCALE" ]; then
    echo "SKIP: no UTF-8 locale available"
    exit 0
fi

out=$(COLORTERM=truecolor LC_ALL="$UTF8_LOCALE" script -qc "$BIN fixtures/tui-glyphs.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'GLYPH_OK' || { echo "FAIL: GLYPH_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
