#!/usr/bin/env bash
# Fill-share on a ROW's main axis (isRowParent branch): a fillWidth scroll widget
# in a horizontal stack must share the bounded width with a sibling, leaving room
# for a sidebar instead of claiming the whole row. Companion to the vertical
# test-tui-fill-share.sh. See plans/done/016-tui-scroll-fill.md.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$("$BIN" fixtures/tui-fill-share-h.qml 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'FILL_SHARE_H_OK' || {
    echo "FAIL: FILL_SHARE_H_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL' && {
    echo "FAIL: assertion failed"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
