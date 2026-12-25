#!/usr/bin/env bash
# Fill-share regression: scroll/clip widgets (List/SelectionList/Table/Tree/
# TextEdit) given fillHeight in a vertical stack must share the bounded axis
# with siblings — keeping a trailing footer visible (header/body/footer) instead
# of claiming the whole offered height via their content measure and clipping
# the footer. See plans/done/016-tui-scroll-fill.md.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$("$BIN" fixtures/tui-fill-share.qml 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'FILL_SHARE_OK' || {
    echo "FAIL: FILL_SHARE_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL' && {
    echo "FAIL: assertion failed"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
