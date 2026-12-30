#!/usr/bin/env bash
# examples/embed/repl-window.cpp with --selftest: it evaluates 6*7 and calls the window from JS.
# Skipped if it was not built.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
GUI="$(dirname "$BIN")/qore-embed-gui"

if [[ ! -x "$GUI" ]]; then
    echo "SKIP: qore-embed-gui not built (Qt Widgets absent / examples off)"
    exit 0
fi

fails=0
# Headless: offscreen QPA. Run from the build dir so Qore/Tui plugins resolve.
out=$(cd "$(dirname "$GUI")" && QT_QPA_PLATFORM=offscreen "$GUI" --selftest 2>&1)
rc=$?

[[ "$rc" == "0" ]] || { echo "FAIL: gui exit code: got '$rc', want 0"; fails=$((fails+1)); }

check_has() { grep -qF "$1" <<<"$out" || { echo "FAIL: missing line: $1"; fails=$((fails+1)); }; }
check_has "selftest result: 42"     # engine evaluated 6*7
check_has "hi from JS"              # ui.echo() reached the live GUI widget

if [[ "$fails" -ne 0 ]]; then
    echo "----- gui output -----"; echo "$out"; echo "----------------------"
    exit 1
fi
echo "ok: GUI embedding demo"
exit 0
