#!/usr/bin/env bash
# requires: network httpserver
# A certificate file may hold intermediate certificates after the own one, and both
# TLS ends send all of them: a peer that knows only the root has no other way to
# verify (plans/030-global-review.md, R3-13).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v openssl >/dev/null || { echo "SKIP: no openssl"; exit 0; }
tmp=$(mktemp -d); srv=; trap '[ -z "$srv" ] || kill $srv 2>/dev/null; rm -rf "$tmp"' EXIT
fail=0
cd "$tmp"
{
    openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=root" -keyout root.key -out root.pem
    openssl req -newkey rsa:2048 -nodes -subj "/CN=middle" -keyout mid.key -out mid.csr
    openssl x509 -req -in mid.csr -CA root.pem -CAkey root.key -CAcreateserial -days 2 -out mid.pem \
        -extfile <(printf 'basicConstraints=critical,CA:TRUE\n')
    openssl req -newkey rsa:2048 -nodes -subj "/CN=localhost" -keyout leaf.key -out leaf.csr
    openssl x509 -req -in leaf.csr -CA mid.pem -CAkey mid.key -CAcreateserial -days 2 -out leaf.pem \
        -extfile <(printf 'subjectAltName=DNS:localhost,IP:127.0.0.1\n')
    cat leaf.pem mid.pem >chain.pem
} >openssl.log 2>&1 || { echo "FAIL: openssl"; cat openssl.log; exit 1; }

"$BIN" -e "var web = new (require('qore:httpserver').HttpServer)(); web.get('/', function () { return 'x' });
           print('PORT ' + web.listenTls('$tmp/chain.pem', '$tmp/leaf.key', '127.0.0.1', 0))" >server.log 2>&1 & srv=$!
for _ in $(seq 100); do grep -q PORT server.log && break; sleep 0.05; done
port=$(sed -n 's/PORT //p' server.log)
out=$(timeout 10 openssl s_client -connect "127.0.0.1:$port" -CAfile root.pem -verify_return_error </dev/null 2>&1)
if grep -q "Verify return code: 0 (ok)" <<<"$out"; then echo "  ok: HttpServer.listenTls sends the chain"
else echo "FAIL: listenTls: $(grep -i "verif" <<<"$out" | head -3)"; fail=1; fi
kill $srv; wait $srv 2>/dev/null

# The client certificate of a QSslSocket, the same way round.
openssl s_server -accept 127.0.0.1:0 -cert chain.pem -key leaf.key -CAfile root.pem -Verify 3 -verify_return_error \
    >s_server.log 2>&1 </dev/zero & srv=$!
for _ in $(seq 100); do grep -q "^ACCEPT" s_server.log && break; sleep 0.05; done
port=$(sed -n 's/^ACCEPT.*:\([0-9]*\)$/\1/p' s_server.log | head -1)
timeout 10 "$BIN" -e "var N = require('qore:network'), s = new N.QSslSocket(); s.setPeerVerifyMode(0);
    print(s.setLocalCertificateFromFile('$tmp/chain.pem'), s.setPrivateKeyFromFile('$tmp/leaf.key'));
    s.encrypted.connect(function () { setTimeout(function () { exit(0) }, 300) });
    s.errorOccurred.connect(function () { print(s.errorString()); exit(1) });
    s.connectToHostEncrypted('127.0.0.1', $port)" >client.log 2>&1
if grep -q "CN *= *localhost" s_server.log && ! grep -qi "verify error\|verify failed" s_server.log; then echo "  ok: QSslSocket sends the chain"
else echo "FAIL: QSslSocket:"; cat client.log; grep -ai "verif\|error" s_server.log | head -5; fail=1; fi
[ $fail = 0 ] && echo "OK: tls chain"
exit $fail
