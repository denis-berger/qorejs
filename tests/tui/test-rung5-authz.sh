#!/usr/bin/env bash
# Per-peer authorization on the STATE seam (plans/021-remote-authz.md): the
# hello/welcome handshake, per-principal interface projection, inbound set/call
# enforcement, and the no-hello timeout. The device fixture carries an `_acl`;
# the host is started with QOREJS_REMOTE_TOKENS (principal:credential, flat
# roles). A raw wire client (rung5-authz.js) speaks hello per role and asserts
# what each may see and touch, exactly as a hostile peer would.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="fixtures/device-authz.qml"
TOKENS='admin:s3cr3t,ops:0psT0ken,ro:public'

srv_log=$(mktemp)
dump=$(mktemp -d)
cleanup() {
    [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null
    rm -rf "$dump"
    rm -f "$srv_log"
}
trap cleanup EXIT

# QOREJS_SERVE_SOURCE is OFF, so srcget is refused at the master switch for
# everyone — the `src` capability is covered by test-rung5-source.sh + the
# codegen projection, not re-tested here.
QOREJS_REMOTE_TOKENS="$TOKENS" "$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# 1) per-role raw-wire checks: each principal gets exactly its projected surface,
#    inbound enforcement refuses the rest, a bad token is unauthorized, and a
#    silent socket is dropped by the hello timeout.
for mode in ro ops admin bad proto nohello; do
    out=$(QOREJS_CONNECT_TIMEOUT=8000 "$BIN" rung5-authz.js "127.0.0.1:$port" "$mode" 2>&1)
    rc=$?
    echo "$out" | grep -q 'RUNG5 AUTHZ ALL PASS' \
        || { echo "FAIL: mode '$mode' (rc=$rc)"; echo "$out"; exit 1; }
    echo "ok: mode '$mode'"
done

# 2) the projection reaches a REAL client: a ro --remote-state peer's generated
#    proxy must omit the admin-only `reboot`, the ops-only `toggleLed`, the
#    admin-only `secret`, and the ledOn setter (ro may read ledOn but not write).
QOREJS_REMOTE_TOKEN=public QOREJS_PROXY_DUMP="$dump" QOREJS_CONNECT_TIMEOUT=8000 \
    "$BIN" --remote-state "127.0.0.1:$port" fixtures/authz-app.qml >/dev/null 2>&1 \
    || { echo "FAIL: ro client did not complete"; exit 1; }
proxy="$dump/Device/AuthzDevice.qml"
[ -f "$proxy" ] || { echo "FAIL: proxy not generated at $proxy"; ls -R "$dump"; exit 1; }
grep -q reboot "$proxy" && { echo "FAIL: ro proxy leaks reboot"; exit 1; }
grep -q toggleLed "$proxy" && { echo "FAIL: ro proxy leaks toggleLed"; exit 1; }
grep -q secret "$proxy" && { echo "FAIL: ro proxy leaks secret"; exit 1; }
grep -q 'function setLedOn' "$proxy" && { echo "FAIL: ro proxy has a ledOn setter"; exit 1; }
grep -q 'ledOn' "$proxy" || { echo "FAIL: ro proxy dropped readable ledOn"; exit 1; }
echo "ok: ro projected proxy omits reboot/toggleLed/secret/setLedOn, keeps ledOn"

# 3) the production shape: an upgrade gate (QOREJS_REMOTE_TOKEN) IN FRONT of the
#    principal table. The gate secret is shared, so it cannot also name a peer —
#    a client sends it in the header and its own identity in the hello. Presented
#    as the identity too (no QOREJS_REMOTE_PRINCIPAL_TOKEN), it resolves to the
#    "@" full-surface principal, which is how a legacy deployment keeps working.
kill "$srv_pid" 2>/dev/null; wait "$srv_pid" 2>/dev/null
srv2_log=$(mktemp)
QOREJS_REMOTE_TOKEN=gate-secret QOREJS_REMOTE_TOKENS="$TOKENS" \
    "$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv2_log" 2>&1 &
srv_pid=$!
port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv2_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: gated server exited early"; cat "$srv2_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: gated server never announced a port"; cat "$srv2_log"; exit 1; }
rm -f "$srv_log"; srv_log="$srv2_log"

# 3a) no gate secret ⇒ refused at the upgrade, before any hello.
QOREJS_REMOTE_PRINCIPAL_TOKEN=public QOREJS_CONNECT_TIMEOUT=4000 \
    "$BIN" --remote-state "127.0.0.1:$port" fixtures/authz-app.qml >/dev/null 2>&1 \
    && { echo "FAIL: ungated client got in"; exit 1; }
echo "ok: a peer without the gate secret is refused at the upgrade"

# 3b) gate secret + a principal credential ⇒ that principal's projection.
rm -rf "$dump"; mkdir -p "$dump"
QOREJS_REMOTE_TOKEN=gate-secret QOREJS_REMOTE_PRINCIPAL_TOKEN=public \
QOREJS_PROXY_DUMP="$dump" QOREJS_CONNECT_TIMEOUT=8000 \
    "$BIN" --remote-state "127.0.0.1:$port" fixtures/authz-app.qml >/dev/null 2>&1 \
    || { echo "FAIL: gated ro client did not complete"; cat "$srv_log"; exit 1; }
proxy="$dump/Device/AuthzDevice.qml"
grep -q reboot "$proxy" && { echo "FAIL: gated ro proxy leaks reboot"; exit 1; }
echo "ok: behind the gate, the principal credential still selects the ro projection"

# 3c) gate secret ALONE ⇒ "@", the full surface.
rm -rf "$dump"; mkdir -p "$dump"
QOREJS_REMOTE_TOKEN=gate-secret QOREJS_PROXY_DUMP="$dump" QOREJS_CONNECT_TIMEOUT=8000 \
    "$BIN" --remote-state "127.0.0.1:$port" fixtures/authz-app.qml >/dev/null 2>&1 \
    || { echo "FAIL: legacy client did not complete"; cat "$srv_log"; exit 1; }
grep -q reboot "$proxy" || { echo "FAIL: legacy '@' peer lost reboot"; exit 1; }
grep -q 'function setLedOn' "$proxy" || { echo "FAIL: legacy '@' peer lost the ledOn setter"; exit 1; }
echo "ok: the legacy token alone is the '@' full-surface principal"

echo "OK"
