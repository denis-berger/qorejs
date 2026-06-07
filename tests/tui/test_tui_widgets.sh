#!/usr/bin/env bash
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

run_fixture() {
    local fixture="$1"
    local marker="$2"
    local out clean
    out=$(script -qc "$BIN fixtures/$fixture" /dev/null 2>&1)
    clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
    if printf '%s' "$clean" | grep -q "$marker"; then
        return 0
    else
        echo "FAIL: $marker missing in $fixture"
        echo "--- output ---"
        echo "$clean"
        return 1
    fi
}

fail=0
run_fixture tui_spinner.qml     TUI_SPINNER_OK     || fail=1
run_fixture tui_table.qml       TUI_TABLE_OK       || fail=1
run_fixture tui_grid.qml        TUI_GRID_OK        || fail=1
run_fixture tui_flexwrap.qml    TUI_FLEXWRAP_OK    || fail=1
run_fixture tui_scrollview.qml  TUI_SCROLLVIEW_OK  || fail=1
run_fixture tui_scrollview_flex.qml TUI_SCROLLVIEW_FLEX_OK || fail=1
run_fixture tui_scrollview_bare.qml TUI_SCROLLVIEW_BARE_OK || fail=1
run_fixture tui_scrollview_measured.qml TUI_SCROLLVIEW_MEASURED_OK || fail=1
run_fixture tui_scrollview_border.qml TUI_SCROLLVIEW_BORDER_OK || fail=1
run_fixture tui_scrollview_hscroll.qml TUI_SCROLLVIEW_HSCROLL_OK || fail=1
run_fixture tui_canvas.qml      TUI_CANVAS_OK      || fail=1

if [ "$fail" -ne 0 ]; then
    exit 1
fi

echo "OK"
