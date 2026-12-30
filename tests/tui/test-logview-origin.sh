#!/usr/bin/env bash
# LogView.originFilter (plans/009-tui-remote.md §6.4): with `qorejs --serve` all clients share one
# log, so a LogView shows only what belongs to its session, unless it is told not to. Nothing of
# another one, nor of the host.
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
