#!/usr/bin/env bash
# requires: network httpserver
# What the three serve hosts (--serve, --serve-state, --serve-web) make of their
# configuration at startup (review findings, plans/030-global-review.md):
#   R1-11  only one of QOREJS_TLS_CERT/_KEY: refused, not served in clear text;
#   R1-12  --serve tcp:// with QOREJS_REMOTE_TOKEN: refused, tcp cannot ask for it;
#   R1-16  a refused start binds nothing and never prints the "serving" line;
#   R1-22  documents in a directory whose name means something in a URL (%, #, ?);
#   R1-23  an IPv6 address, in brackets, both sides.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
export QOREJS_QR=0 QOREJS_MDNS=0

tmp=$(mktemp -d); pids=(); bad=0
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null; done; rm -rf "$tmp"; }
trap cleanup EXIT
fail() { echo "FAIL $*"; bad=1; }

S="--serve fixtures/serve-app.qml"
D="--serve-state ../../examples/device/device.qml"
W="--serve-web fixtures/wui-app.qml"

# refused <what it must say> <env...> -- <args...>
refused() {
    local want="$1" envs=() out rc; shift
    while [ "$1" != -- ]; do envs+=("$1"); shift; done; shift
    out=$(env "${envs[@]}" timeout 5 "$BIN" "$@" 2>&1 </dev/null); rc=$?
    [ $rc -eq 1 ] || fail "[${envs[*]} $*] exit $rc, want 1: $out"
    grep -q -- "$want" <<<"$out" || fail "[${envs[*]} $*] does not say '$want': $out"
    grep -q "^serving " <<<"$out" && fail "[${envs[*]} $*] went on to serve: $out"
}
for mode in "$S" "$D" "$W"; do
    refused "QOREJS_TLS_KEY is not"  QOREJS_TLS_CERT=/c.pem -- $mode 127.0.0.1:0
    refused "QOREJS_TLS_CERT is not" QOREJS_TLS_KEY=/k.pem  -- $mode 127.0.0.1:0
    refused "invalid host:port '192.168.1.5'" -- $mode 192.168.1.5
    refused "not valid JSON" QOREJS_REMOTE_ACL=fixtures/serve-app.qml -- $mode 127.0.0.1:0
done
refused "QOREJS_REMOTE_TOKEN needs ws or wss" QOREJS_REMOTE_TOKEN=s -- $S tcp://127.0.0.1:0
refused "no identity channel" QOREJS_REMOTE_TOKENS=a:b -- $S tcp://127.0.0.1:0
refused "wss:// needs" -- $S wss://127.0.0.1:0
refused "listen failed on" -- $S 203.0.113.1:4242
[ $bad -eq 0 ] && echo "ok: a configuration that cannot be served is refused, with a reason"

# up <name> <args...>: starts a host, sets $on to what it says it is bound to.
up() {
    local log="$tmp/$1.log"; shift
    "$BIN" "$@" >"$log" 2>&1 &
    pids+=("$!"); on=""
    for _ in $(seq 1 60); do
        on=$(sed -n 's/^serving .* on \(.*:[0-9]*\) (.*/\1/p' "$log")
        [ -n "$on" ] && return 0
        kill -0 "${pids[-1]}" 2>/dev/null || break
        sleep 0.05
    done
    fail "did not start: $* — $(cat "$log")"; return 1
}

# --- paths -----------------------------------------------------------------------
odd="$tmp/a%20b #c?d"
mkdir -p "$odd"
cp ../../examples/device/device.qml fixtures/serve-app.qml fixtures/wui-app.qml \
   fixtures/wui-device-app.qml fixtures/devhome.qml rung5-check.qml "$odd/"
up p1 --serve "$odd/serve-app.qml" 127.0.0.1:0 &&
    { out=$("$BIN" fixtures/serve-ws-client.js "${on##*:}" 2>&1); grep -q CLIENT_OK <<<"$out" || fail "--serve: $out"; }
up p2 --serve-web "$odd/wui-app.qml" 127.0.0.1:0
up p3 --serve-web "$odd/wui-device-app.qml" 127.0.0.1:0 --device "$odd/devhome.qml"
up p4 --serve-state "$odd/device.qml" 127.0.0.1:0 &&
    { out=$("$BIN" --remote-state "$on" "$odd/rung5-check.qml" 2>&1)
      grep -q 'RUNG5 ALL PASS' <<<"$out" || fail "--remote-state: $out"; }
[ $bad -eq 0 ] && echo "ok: documents under a path with %, # and ?"

# --- IPv6 ---------------------------------------------------------------------------
if ! grep -q "^0\{31\}1 " /proc/net/if_inet6 2>/dev/null; then
    echo "skip: no IPv6 loopback"
else
    up v1 $D "[::1]:0" && {
        [[ "$on" == "[::1]:"* ]] || fail "--serve-state says '$on'"
        grep -q "http://\[::1\]:" "$tmp/v1.log" || fail "no usable page address: $(cat "$tmp/v1.log")"
        curl -s -g -o /dev/null -m 3 "http://$on/" || fail "the printed address does not answer"
        out=$("$BIN" --remote-state "$on" rung5-check.qml 2>&1)
        grep -q 'RUNG5 ALL PASS' <<<"$out" || fail "--remote-state $on: $out"; }
    up v2 $W "[::1]:0" && { curl -s -g -o /dev/null -m 3 "http://$on/" || fail "--serve-web on $on does not answer"; }
    up v3 $S "[::1]:0"
    up v4 --serve fixtures/serve-app.qml "tcp://[::1]:0"
    up v5 $D "::1:0" && [[ "$on" == "[::1]:"* ]] || fail "without brackets: '$on'"
    [ $bad -eq 0 ] && echo "ok: bound to an IPv6 address, printed as one that can be used"
fi

[ $bad -eq 0 ] || exit 1
echo "OK"
