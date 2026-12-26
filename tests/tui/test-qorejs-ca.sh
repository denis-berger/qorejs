#!/usr/bin/env bash
# requires: httpserver
# qorejs-ca (app/qorejs-ca, plans/027-wui-local-home.md §6 private-CA path):
#   1. init + issue: the device cert chains to the CA, names <host>, <host>.local
#      and the given IP, carries serverAuth; the keys are 0600;
#   2. a state host serving that cert is reached over wss with only the CA as
#      trust (QOREJS_TLS_CA, verified for real — no INSECURE), by IP address;
#   3. a cert issued for another address is refused (hostname check);
#   4. a second init refuses to clobber the CA; issue without a CA fails.
# Skips when openssl is unavailable.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
CA_TOOL="$(dirname "$BIN")/qorejs-ca"
command -v openssl >/dev/null 2>&1 || { echo "SKIP: no openssl"; exit 0; }

dir=$(mktemp -d); srv_log="$dir/srv.log"; srv_pid=""
cleanup() { [ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$dir"; }
trap cleanup EXIT
die() { echo "FAIL: $*"; [ -f "$srv_log" ] && cat "$srv_log"; exit 1; }
export QOREJS_CA_DIR="$dir/ca"
ca() { "$BIN" "$CA_TOOL" "$@"; }

# --- 1. init + issue --------------------------------------------------------------
ca init --name "test CA" >/dev/null || die "init"
ca issue devhost 127.0.0.1 >"$dir/issue.out" || die "issue"
cert="$QOREJS_CA_DIR/issued/devhost/cert.pem"; key="$QOREJS_CA_DIR/issued/devhost/key.pem"
grep -q "QOREJS_TLS_CERT=$cert" "$dir/issue.out" || die "issue output: $(cat "$dir/issue.out")"
openssl verify -CAfile "$QOREJS_CA_DIR/ca.pem" "$cert" >/dev/null || die "cert does not chain"
ext=$(openssl x509 -in "$cert" -noout -ext subjectAltName,extendedKeyUsage)
for want in "DNS:devhost" "DNS:devhost.local" "IP Address:127.0.0.1" "TLS Web Server Authentication"; do
    [[ "$ext" == *"$want"* ]] || die "missing $want in: $ext"
done
[ "$(stat -c %a "$key")" = 600 ] && [ "$(stat -c %a "$QOREJS_CA_DIR/ca-key.pem")" = 600 ] \
    || die "keys not 0600"
echo "ok: init + issue (chain, SAN host/.local/IP, serverAuth, 0600 keys)"

# --- 2. wss trusted through the CA ----------------------------------------------------
serve() {
    : >"$srv_log"
    QOREJS_TLS_CERT="$1" QOREJS_TLS_KEY="$2" \
        "$BIN" --serve-state ../../examples/device/device.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/^serving .* on 127\.0\.0\.1:\([0-9]\+\) (wss).*/\1/p' "$srv_log")
        [ -n "$port" ] && return 0
        sleep 0.05
    done
    die "host never served wss"
}
client() {
    QOREJS_TLS_CA="$QOREJS_CA_DIR/ca.pem" QOREJS_CONNECT_TIMEOUT=5000 \
        "$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1
}
serve "$cert" "$key"
out=$(client)
[[ "$out" == *"RUNG5 ALL PASS"* ]] || die "CA-trusted wss client: $out"
echo "ok: wss by IP address verified through the CA alone"
kill "$srv_pid"; wait "$srv_pid" 2>/dev/null; srv_pid=""

# --- 3. wrong name refused ------------------------------------------------------------
ca issue otherhost 10.9.8.7 >/dev/null || die "issue otherhost"
serve "$QOREJS_CA_DIR/issued/otherhost/cert.pem" "$QOREJS_CA_DIR/issued/otherhost/key.pem"
out=$(client)
[[ "$out" == *"RUNG5 ALL PASS"* ]] && die "a cert for another address was accepted"
echo "ok: a cert not naming the address is refused"
kill "$srv_pid"; wait "$srv_pid" 2>/dev/null; srv_pid=""

# --- 4. guards -------------------------------------------------------------------------
# The exit code alone proves nothing: exit() is deferred, so a refusal that
# forgets to stop still exits 1 AFTER doing the damage. Compare the files.
before=$(cat "$QOREJS_CA_DIR/ca-key.pem" "$QOREJS_CA_DIR/ca.pem" | sha256sum)
ca init >/dev/null 2>&1 && die "second init succeeded"
[ "$before" = "$(cat "$QOREJS_CA_DIR/ca-key.pem" "$QOREJS_CA_DIR/ca.pem" | sha256sum)" ] \
    || die "second init clobbered the CA"
QOREJS_CA_DIR="$dir/none" "$BIN" "$CA_TOOL" issue x >/dev/null 2>&1 && die "issue without a CA"
[ -e "$dir/none" ] && die "issue without a CA left files behind"
out=$(ca issue badip notanip 2>&1) && die "issue accepted a bad IP address"
[[ "$out" != *"issued badip"* ]] && [ ! -e "$QOREJS_CA_DIR/issued/badip" ] \
    || die "issue went on after a bad IP address: $out"
echo "ok: init refuses an existing CA; issue needs one"
echo "OK"
