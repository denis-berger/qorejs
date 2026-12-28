#!/usr/bin/env bash
# One change reaches N tabs of examples/wui/tickets (plans/033-wui-web-app.md §6): how long
# until the last one shows it, and what it costs the server. A measurement, NOT a part of
# run-tests.sh:
#
#   TABS="1 25 100" ROUNDS=10 TICKETS=100 tests/tui/wui-fanout-probe.sh
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DIR=../../examples/wui/tickets
TABS="${TABS:-1 25 100}"; ROUNDS="${ROUNDS:-10}"; TICKETS="${TICKETS:-100}"
tmp=$(mktemp -d); pids=()
trap 'for p in "${pids[@]}"; do kill "$p" 2>/dev/null; done; rm -rf "$tmp"' EXIT

run() {   # run <n> <tabs> <path>: a server of its own
    local d="$tmp/$1" port=""; mkdir "$d"
    TICKETS_DB="$d/db" QOREJS_MAX_SESSIONS=$(( $2 + 8 )) QOREJS_QR=0 "$BIN" --serve-web $DIR/app.qml 127.0.0.1:0 \
        --shared-state $DIR/tickets.qml >"$d/log" 2>&1 &
    local srv=$!; pids+=("$srv")
    for _ in $(seq 100); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$d/log" | head -1); [ -n "$port" ] && break; sleep 0.05
    done
    "$BIN" -e 'const S = require("qore:sql"), db = new S.QSqlDatabase("QSQLITE"); db.setDatabaseName(argv[1]); db.open();
               const q = new S.QSqlQuery(db); db.transaction();
               for (let i = 1; i <= argv[2]; i++) if (!q.exec("INSERT INTO ticket (title, text, author, created) VALUES (\"Ticket number " + i + "\", \"text\", \"ada\", 0)")) console.error(q.lastError().text);
               db.commit(); exit(0)' "$d/db" "$TICKETS"
    timeout 60 "$BIN" wui-fanout-probe.js "127.0.0.1:$port" "$2" "$3" "$ROUNDS" "$srv" >"$d/out" 2>&1
    kill "$srv"
}
echo "$TICKETS open tickets, $ROUNDS comments on ticket 1, one a second; medians in ms after the click"
printf '%5s %-10s %6s %6s %9s %11s %7s %7s\n' tabs "all on" first last "last, max" "server cpu" frames bytes
i=0
for n in $TABS; do for path in / /ticket/1 /ticket/2; do i=$((i + 1)); run "$i" "$n" "$path" & done; done
wait $(jobs -p)
for f in $(seq "$i"); do
    grep -v '^ROW' "$tmp/$f/out"
    grep '^ROW' "$tmp/$f/out" | while read -r _ a b c d e g h k; do printf '%5s %-10s %6s %6s %9s %11s %7s %7s\n' "$a" "$b" "$c" "$d" "$e" "$g" "$h" "$k"; done
done
