#!/usr/bin/env bash
# requires: network
# QTcpSocket and QSslSocket without the event loop, against a server that is not Qt
# (plans/030-global-review.md, R14-21).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
command -v openssl >/dev/null || { echo "SKIP: no openssl"; exit 0; }
tmp=$(mktemp -d); trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$tmp"' EXIT
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" -days 2 \
    -subj /CN=localhost 2>/dev/null || { echo "FAIL: openssl"; exit 1; }

cat >"$tmp/server.py" <<'PY'
import socket, ssl, sys, threading, time

def serve(listener, tls):
    peer, _ = listener.accept()
    if tls:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(sys.argv[1] + "/cert.pem", sys.argv[1] + "/key.pem")
        peer = context.wrap_socket(peer, server_side=True)
    time.sleep(0.2)
    peer.sendall(b"line1\nrest")
    peer.sendall(b"got " + peer.recv(100))
    peer.close()

listeners = [socket.create_server(("127.0.0.1", 0)) for _ in range(2)]
print(*(l.getsockname()[1] for l in listeners), flush=True)
threads = [threading.Thread(target=serve, args=(l, i == 1), daemon=True) for i, l in enumerate(listeners)]
for t in threads: t.start()
for t in threads: t.join(20)
PY
cat >"$tmp/client.js" <<'JS'
var N = require("qore:network"), t = require(argv[1] + "/../lib/test.js");
function talk(s, port) {
    var start = Date.now();
    t.ok(s.waitForReadyRead(5000) && Date.now() - start > 50, "it waited");
    while (s.bytesAvailable() < 10) t.ok(s.waitForReadyRead(5000), s.errorString());
    t.ok(s.canReadLine());
    t.equal(s.readLine().toString(), "line1\n");
    t.ok(!s.canReadLine() && !s.atEnd());
    t.equal(s.readAll().toString(), "rest");
    t.ok(s.atEnd());
    t.equal(s.write("ping"), 4);
    t.ok(s.bytesToWrite() >= 4 && s.waitForBytesWritten(5000));
    t.deepEqual([s.peerAddress(), s.peerPort(), s.localAddress(), s.isValid()],
                ["127.0.0.1", port, "127.0.0.1", true]);
    t.ok(s.waitForDisconnected(5000), s.errorString());
    t.equal(s.readAll().toString(), "got ping");
    t.equal(s.state(), 0);
}
t.run("QTcpSocket", function () {
    var s = new N.QTcpSocket();
    s.connectToHost("127.0.0.1", Number(argv[2]));
    t.ok(s.waitForConnected(5000), s.errorString());
    talk(s, Number(argv[2]));
});
t.run("QSslSocket", function () {
    var s = new N.QSslSocket();
    s.setProtocol(N.QSslSocket.TlsV1_2);
    s.setPeerVerifyMode(N.QSslSocket.VerifyNone);
    t.deepEqual([s.protocol(), s.peerVerifyMode()], [N.QSslSocket.TlsV1_2, N.QSslSocket.VerifyNone]);
    s.connectToHostEncrypted("127.0.0.1", Number(argv[3]));
    t.ok(s.waitForEncrypted(5000) && s.isEncrypted(), s.errorString());
    talk(s, Number(argv[3]));
});
N.QHostInfo.reverse("127.0.0.1").then(function (name) {
    t.run("QHostInfo.reverse", function () { t.ok(name.length > 0); });
    return N.QHostInfo.reverse("not an address").then(function () { return "no error"; }, function (e) { return e; });
}).then(function (e) {
    t.run("reverse of no address", function () { t.match(e.message || e, /invalid address/); });
    t.summary();
});
JS
python3 "$tmp/server.py" "$tmp" >"$tmp/ports" &
for _ in $(seq 100); do [ -s "$tmp/ports" ] && break; sleep 0.05; done
read -r tcp tls <"$tmp/ports" || { echo "FAIL: no server"; exit 1; }
timeout 30 "$BIN" "$tmp/client.js" "$PWD" "$tcp" "$tls"
