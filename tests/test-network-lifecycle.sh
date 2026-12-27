#!/usr/bin/env bash
# requires: network httpserver
# A socket, server or lookup holds the event loop while it has work, and not a
# moment longer: a connection that never came up kept the process for good, and an
# accepted one did not keep it at all (plans/030-global-review.md, R3-6, R3-20).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
# The process waits for a lookup under way: a name server that is down must not take
# longer than the limit of check().
export RES_OPTIONS="timeout:1 attempts:1"

NET="var N = require('qore:network');"
WEB="var H = require('qore:httpserver');"

check() {   # check <name> <expected output, lines joined by |> <script>
    local out rc
    out=$(timeout 10 "$BIN" -e "$3" 2>/dev/null); rc=$?
    out=$(tr '\n' '|' <<<"$out"); out=${out%|}
    if [ $rc = 0 ] && [ "$out" = "$2" ]; then echo "  ok: $1"
    else echo "FAIL: $1: exit $rc (124 = never ended), output '$out', expected '$2'"; touch "$tmp/failed"; fi
}

check "tcp refused" "refused" "$NET
    var s = new N.QTcpSocket();
    s.errorOccurred.connect(function () { print('refused') });
    s.connectToHost('127.0.0.1', 9)" &
check "tcp aborted while connecting" "aborted" "$NET
    var s = new N.QTcpSocket(); s.connectToHost('10.255.255.1', 9);
    setTimeout(function () { s.abort(); print('aborted') }, 50)" &
check "tcp refused, then connected from the handler" "refused|up|down" "$NET
    var srv = new N.QTcpServer(), s = new N.QTcpSocket();
    srv.newConnection.connect(function () { srv.nextPendingConnection().disconnectFromHost(); srv.close() });
    s.errorOccurred.connect(function () {
        if (s.error() !== N.QTcpSocket.ConnectionRefusedError) return;
        print('refused'); srv.listen('127.0.0.1', 0); s.connectToHost('127.0.0.1', srv.serverPort()) });
    s.connected.connect(function () { print('up') });
    s.disconnected.connect(function () { print('down') });
    s.connectToHost('127.0.0.1', 9)" &
check "tls refused" "refused" "$NET
    var s = new N.QSslSocket();
    s.errorOccurred.connect(function () { print('refused') });
    s.connectToHostEncrypted('127.0.0.1', 9)" &
check "tls handshake refused" "failed" "$NET
    var srv = new N.QTcpServer(), s = new N.QSslSocket();
    srv.newConnection.connect(function () {
        var c = srv.nextPendingConnection(); srv.close();
        c.readyRead.connect(function () { c.write('this is not TLS\r\n\r\n'); c.disconnectFromHost() }) });
    srv.listen('127.0.0.1', 0);
    var told = false;
    s.errorOccurred.connect(function () { if (!told) print('failed'); told = true });
    s.connectToHostEncrypted('127.0.0.1', srv.serverPort())" &
check "udp bind fails" "true|false" "$NET
    var a = new N.QUdpSocket(), b = new N.QUdpSocket();
    print(a.bindAddress('127.0.0.1', 0)); print(b.bindAddress('127.0.0.1', a.localPort())); a.close()" &
check "lookup whose session goes" "gone" "
    var s = new Session();
    s.evaluate(\"require('qore:network').QHostInfo.lookup('nonexistent.invalid'); 1\");
    s.destroy(); print('gone')" &
check "WebSocket refused" "error|closed" "$WEB
    var c = new H.WebSocket(), seen = [];
    c.error.connect(function () { seen.push('error') });
    c.closed.connect(function () { seen.push('closed') });
    setTimeout(function () { print(seen.sort().reverse().join('\n')) }, 300);
    c.open('ws://127.0.0.1:9/')" &
check "WebSocket aborted while connecting" "closed" "$WEB
    var c = new H.WebSocket(); c.closed.connect(function () { print('closed') });
    c.open('ws://10.255.255.1:9/'); setTimeout(function () { c.abort() }, 50)" &
check "accepted connection outlives its server" "got hello|bye" "$NET
    var srv = new N.QTcpServer(), c = new N.QTcpSocket();
    srv.newConnection.connect(function () {
        var s = srv.nextPendingConnection();
        s.readyRead.connect(function () { print('got', s.readAll().toString()); s.disconnectFromHost() });
        s.disconnected.connect(function () { print('bye') });
        srv.close(); srv = null; gc() });
    srv.listen('127.0.0.1', 0);
    var p = new QProcess(); // a client of its own: one here would hold the loop
    p.startDetached('$BIN', ['-e', 'var c = new (require(\"qore:network\").QTcpSocket)(); c.connectToHost(\"127.0.0.1\", ' + srv.serverPort() + '); setTimeout(function () { c.write(\"hello\") }, 300)'])" &
check "connection nobody took goes with its server" "end" "$NET
    var srv = new N.QTcpServer(), c = new N.QTcpSocket();
    srv.newConnection.connect(function () { srv.close(); srv = null; gc(); print('end') });
    srv.listen('127.0.0.1', 0); c.connectToHost('127.0.0.1', srv.serverPort())" &
wait
[ ! -e "$tmp/failed" ] || exit 1
echo "OK: network lifecycle"
