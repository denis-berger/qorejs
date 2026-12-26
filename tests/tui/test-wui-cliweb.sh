#!/bin/bash
# requires: sql httpserver
# CliWeb (plans/done/024-cli-wui.md slices 2-4): the pure-QML `CliWeb` module over
# lib/cli.js, served by --serve-web and driven four ways —
#   1. `cli`        the real wui.js patcher against the fake DOM (deep link,
#                   nav, table = print, bool tint, help, push, poll-storm)
#   1b.`cli-write`  the write path: dirty-only set, field errors, add, remove
#                   with confirm across a reorder, typed + free verbs, export
#   2. `cli-hostile` a viewer-principal raw client: readOnly must mean the
#                   write controls are never CREATED (zero button/input/form
#                   in the dump), not hidden
#   3. `cli-admin`  examples/wui/cli-admin.qml end to end (sql/qobject/live)
# The fixture (fixtures/cli-web.qml) builds its own core in the session
# engine (a QJSValue never crosses engines) over array/live/qobject backends.
cd "$(dirname "$0")" || exit 1

BIN="${QOREJS_BIN:-../../build/qorejs}"
APP="fixtures/cli-web.qml"
tmp=$(mktemp -d)
srv_pid=""
cleanup() {
    [ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT
die() { echo "FAIL: $*"; [ -f "$tmp/srv.log" ] && sed 's/^/  srv| /' "$tmp/srv.log" | tail -15; exit 1; }

start_server() {
    : >"$tmp/srv.log"
    "$BIN" --serve-web "$@" >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 100); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
        [ -n "$port" ] && return 0
        kill -0 "$srv_pid" 2>/dev/null || die "server exited early"
        sleep 0.05
    done
    die "server never announced a port"
}
stop_server() { kill "$srv_pid" 2>/dev/null; wait "$srv_pid" 2>/dev/null; srv_pid=""; }
check() {   # <mode> <marker> [args...]
    local m="$1" want="$2"; shift 2
    local out
    out=$(timeout 40 "$BIN" wui-dom-check.js "$m" "127.0.0.1:$port" "$@" 2>&1)
    printf '%s\n' "$out" | grep '^PASS' | sed 's/^/  /'
    printf '%s' "$out" | grep -q "$want" || { echo "$out"; die "$m: no '$want'"; }
}

# --- 1. the read path -------------------------------------------------------------
start_server "$APP" 127.0.0.1:0
check cli 'CLI OK'
# The module's web/ folder is served — and ONLY it (never its QML).
code() { curl -s -o /dev/null -w '%{http_code} %{content_type}' "http://127.0.0.1:$port$1"; }
[ "$(code /_qore/mod/CliWeb/cli.css)" = "200 text/css" ] || die "module stylesheet not served: $(code /_qore/mod/CliWeb/cli.css)"
for p in /_qore/mod/CliWeb/CliView.qml /_qore/mod/CliWeb/qmldir /_qore/mod/CliWeb/web/cli.css \
         /_qore/mod/Wui/Div.qml /_qore/mod/; do
    case "$(code "$p")" in 200*) die "served $p";; esac
done
grep -q "module assets: CliWeb" "$tmp/srv.log" || die "no module-assets line"
echo "ok: /_qore/mod/CliWeb/cli.css served; module QML/qmldir are not"
echo "ok: CliWeb read path — deep link, nav, table, tint, help, push, poll-storm"
check cli-write 'CLI-WRITE OK'
echo "ok: CliWeb write path — set/add/remove/verbs/export"
stop_server

# --- 1b. an on-disk module's web/ folder is served too (§9.14) ----------------------
mkdir -p "$tmp/mods/DiskMod/web"
echo 'module DiskMod' >"$tmp/mods/DiskMod/qmldir"
echo '.diskmod{}' >"$tmp/mods/DiskMod/web/disk.css"
QML_IMPORT_PATH="$tmp/mods" start_server "$APP" 127.0.0.1:0
[ "$(code /_qore/mod/DiskMod/disk.css)" = "200 text/css" ] \
    || die "on-disk module stylesheet not served: $(code /_qore/mod/DiskMod/disk.css)"
[ "$(curl -s "http://127.0.0.1:$port/_qore/mod/DiskMod/disk.css")" = ".diskmod{}" ] \
    || die "on-disk module stylesheet content"
grep -qE "module assets: .*DiskMod" "$tmp/srv.log" || die "no DiskMod in the module-assets line"
stop_server
echo "ok: a module on disk (QML_IMPORT_PATH) has its web/ folder served"

# --- 2. readOnly viewer: write controls never created ------------------------------
QOREJS_REMOTE_TOKENS="viewer:vtoken" start_server "$APP" 127.0.0.1:0
curl -s -o /dev/null -c "$tmp/jar" -X POST -H "Origin: http://127.0.0.1:$port" \
     -H 'Content-Type: application/json' --data '{"token":"vtoken"}' \
     "http://127.0.0.1:$port/_qore/login"
cookie=$(awk '$6 ~ /^qore_session_/ { print $6 "=" $7 }' "$tmp/jar" | tail -1)
[ -n "$cookie" ] || die "no session cookie"
check cli-hostile 'CLI-HOSTILE OK' "$cookie"
stop_server
echo "ok: readOnly viewer — zero write controls in the dump"

# --- 3. the example: examples/wui/cli-admin.qml over a scratch SQLite file ---------
export QORE_ADMIN_DB="$tmp/admin.sqlite"
start_server ../../examples/wui/cli-admin.qml 127.0.0.1:0 --web-root ../../examples/wui/web
check cli-admin 'CLI-ADMIN OK'
stop_server
echo "ok: examples/wui/cli-admin.qml — sql, qobject, live over one tree"

echo "PASS: test-wui-cliweb.sh"
