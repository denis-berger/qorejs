#!/usr/bin/env bash
# v0.11 Tier 3: Theme (color/attribute palette). Verifies role resolution by
# tree-walk, the built-in "nord" palette, explicit per-widget override, and the
# inherit:false isolation cut-off. Forces COLORTERM=truecolor so the emitted SGR
# carries the exact role colors; uses script(1) for a PTY (Screen needs a TTY).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(COLORTERM=truecolor script -qc "$BIN fixtures/tui_theme.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r')

printf '%s' "$clean" | grep -q 'THEME_OK' || { echo "FAIL: THEME_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
