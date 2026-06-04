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
run_fixture tui_inline_basic.qml          INLINE_BASIC_OK          || fail=1
run_fixture tui_inline_log.qml            INLINE_LOG_OK            || fail=1
run_fixture tui_inline_console.qml        INLINE_CONSOLE_OK        || fail=1
run_fixture tui_inline_focus.qml          INLINE_FOCUS_OK          || fail=1
run_fixture tui_inline_exit_clear.qml     INLINE_EXIT_CLEAR_OK     || fail=1
run_fixture tui_inline_double.qml         INLINE_DOUBLE_OK         || fail=1
run_fixture tui_inline_multiline_log.qml  INLINE_MULTILINE_OK      || fail=1

if [ "$fail" -ne 0 ]; then
    exit 1
fi

echo "OK"
