#!/usr/bin/env bash
# requires: httpserver
# Principal → document map (plans/021-remote-authz.md §6 knob 2). A principal selects
# the served .qml via QOREJS_SERVE_DOCS; an unmapped principal falls back to the
# argv document. The served docs also declare `property string principal`
# (knob 1) — the host sets it before componentComplete.
#   ops   → DOC_A   (mapped)
#   admin → DOC_B   (mapped)
#   ro    → AUTHZ_OK (unmapped ⇒ argv fallback)
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp); srv_pid=""; port=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

start_host() {
    : >"$srv_log"
    QOREJS_REMOTE_TOKENS='ops:opstok,admin:admtok,ro:rotok' \
    QOREJS_SERVE_DOCS='ops:fixtures/serve-authz-doc-a.qml,admin:fixtures/serve-authz-doc-b.qml' \
        "$BIN" --serve fixtures/serve-authz-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }
}
stop_host() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; srv_pid=""; }

check() {   # $1 = token, $2 = expected MARK tag
    local out
    out=$("$BIN" fixtures/serve-authz-client.js "$port" "$1" 2>&1)
    printf '%s\n' "$out" | grep -q "^MARK $2\$" || {
        echo "FAIL: token '$1' expected $2"; echo "$out"; exit 1; }
}

start_host
check opstok  DOC_A
check admtok  DOC_B
check rotok   AUTHZ_OK       # unmapped ⇒ argv fallback
stop_host

echo "OK"
