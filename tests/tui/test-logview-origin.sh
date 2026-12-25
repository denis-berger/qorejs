#!/usr/bin/env bash
# LogView.originFilter (plans/009-tui-remote.md §6.4). Log.history() is the
# PROCESS-wide ring, while a `qorejs --serve` host runs one engine per client —
# so a LogView inside a served document shows every OTHER client's records
# unless it is scoped to its own session. Headless (QOREJS_TTY=buffer): the
# assertions read the view's `rows`, so no pty and no pyte are needed.
#
#   1. a scoped view keeps its own session's record;
#   2. it drops another session's — the leak this closes;
#   3. it drops an un-attributed (host) record — same rule as the backend filter;
#   4. an explicitly unscoped view still sees all three (opt-out survives).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(QOREJS_TTY=buffer "$BIN" fixtures/tui-logview-origin.qml 2>&1) || {
    echo "FAIL: fixture exited nonzero"; echo "$out"; exit 1; }

scoped=$(printf '%s\n' "$out" | sed -n 's/^SCOPED //p')
unscoped=$(printf '%s\n' "$out" | sed -n 's/^UNSCOPED //p')

[ -n "$scoped" ] || { echo "FAIL: fixture printed no scoped view"; echo "$out"; exit 1; }

[ "$scoped" = "own-session" ] || {
    echo "FAIL: scoped view should hold exactly its own session's record, got: $scoped"
    echo "$out"; exit 1; }

case "$unscoped" in
    *own-session*other-session*host-record*) ;;
    *) echo "FAIL: unscoped view lost records, got: $unscoped"; echo "$out"; exit 1 ;;
esac

echo "OK"
