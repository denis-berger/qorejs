#!/usr/bin/env bash
# requires: httpserver network
# What a client can make a server keep in memory: request bodies, messages, files it loads slowly,
# messages it does not read; and the answers a client script is done with. Judged by the peak of
# the resident size (plans/030-global-review.md, R3-5, R3-9 to R3-12, R1-14).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
command -v openssl >/dev/null && openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=localhost \
    -keyout "$tmp/key.pem" -out "$tmp/cert.pem" 2>/dev/null
mkdir "$tmp/site"; truncate -s 150M "$tmp/site/big.bin"

cat >"$tmp/server.js" <<'JS'
var H = require("qore:httpserver"), web = new H.HttpServer(), what = argv[1], live = 0;
web.serveStatic(argv[2] + "/site", "/");
web.post("/post", function (r) { return "got " + r.body.byteLength });
web.post("/slowpost", function (r) { return new Promise(function (ok) { setTimeout(function () { ok("late " + r.body.byteLength) }, 300) }) });
if (what === "small") web.setMaximumBodySize(1000);
if (what === "nolimit") { web.setMaximumBodySize(-1); web.setMaxAllowedIncomingMessageSize(-1) }
if (what === "smallmessage") web.setMaxAllowedIncomingMessageSize(1000);
if (what === "backlog") web.setMaximumBacklog(4 << 20);
web.ws("/echo", function (w) {
    w.message.connect(function (t) { w.send("got " + t.length) });
    w.binaryMessage.connect(function (b) { w.send("got " + b.byteLength) });
    w.closed.connect(function (code) { print("closed " + code) });
});
var mega = new ArrayBuffer(1 << 20);
web.ws("/flood", function (w) {         // sends whether the peer reads or not
    var n = 0, t = setInterval(function () { n++; if (!w.send(mega)) { clearInterval(t); print("send() says 0") } }, 5);
    w.closed.connect(function (code, why) { clearInterval(t); print("closed " + code + " " + why) });
});
web.ws("/polite", function (w) {        // stops while more than 1 MB waits
    var t = setInterval(function () { if (w.bytesToWrite() < 1 << 20) w.send(mega) }, 5), top = 0;
    var s = setInterval(function () { top = Math.max(top, w.bytesToWrite()) }, 5);
    w.closed.connect(function () { clearInterval(t); clearInterval(s); print("most waiting: " + (top <= 3 << 20 && top >= 1 << 20)) });
});
web.ws("/leave", function (w) {         // closes on a peer that reads nothing
    for (var i = 0; i < 16; i++) w.send(mega);
    w.close(1000, "bye"); var t0 = Date.now();
    w.closed.connect(function () { print("stalled close took " + (Date.now() - t0 < 12000 ? "seconds" : "too long")) });
});
web.stream("GET", "/stream", function (q, res) {
    var t = setInterval(function () { if (res.bytesToWrite() < 1 << 20) res.write(mega) }, 5), told = 0;
    res.bytesWritten.connect(function () { told++ });
    res.closed.connect(function () { clearInterval(t); print("the client left, write() is " + res.write("x") + ", told " + (told > 0)) });
});
print("PORT " + (argv[3] === "tls" ? web.listenTls(argv[2] + "/cert.pem", argv[2] + "/key.pem", "127.0.0.1", 0) : web.listen("127.0.0.1", 0)));
JS

cat >"$tmp/client.py" <<'PY'
import base64, os, re, socket, ssl, struct, subprocess, sys, time
binary, tmp, case, mode, transport = sys.argv[1:6]
srv = subprocess.Popen([binary, tmp + "/server.js", mode, tmp, transport], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
port = int(srv.stdout.readline().split()[1])
def peak(): return int(re.search(r"VmHWM:\s+(\d+)", open("/proc/%d/status" % srv.pid).read())[1]) >> 10
def dial(small=False):
    s = socket.socket()
    if small: s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536)
    s.connect(("127.0.0.1", port))
    if transport == "tls":
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT); c.check_hostname = False; c.verify_mode = ssl.CERT_NONE
        s = c.wrap_socket(s)
    s.settimeout(10); return s
def ws(path, **k):
    s = dial(**k)
    s.sendall(("GET %s HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n" % (path, base64.b64encode(os.urandom(16)).decode())).encode())
    head = b""
    while not head.endswith(b"\r\n\r\n"): head += s.recv(1)
    return s
def frame(op, data, fin=True):
    n = len(data); b = bytes([(0x80 if fin else 0) | op])
    b += bytes([0x80 | n]) if n < 126 else bytes([0xfe]) + struct.pack(">H", n) if n < 65536 else bytes([0xff]) + struct.pack(">Q", n)
    return b + b"\0\0\0\0" + data
def answer(s):
    data = b""
    try:
        while b"\r\n\r\n" not in data:
            b = s.recv(65536)
            if not b: break
            data += b
    except OSError: pass
    return data.split(b"\r\n")[0].decode() or "nothing"
def push(s, blocks):     # sends until the server stops it
    sent = 0
    try:
        for b in blocks: s.sendall(b); sent += len(b)
    except OSError: pass
    return sent >> 20
M = b"x" * (1 << 20)
def said(): srv.terminate(); return "; ".join(srv.stdout.read().split("\n")).strip("; ")
r = ""
if case == "body":
    s = dial(); push(s, [b"POST /none HTTP/1.1\r\nHost: x\r\nContent-Length: 209715200\r\n\r\n"] + [M] * 200); r = answer(s)
elif case == "chunks":
    s = dial(); push(s, [b"POST /none HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n"] + [b"100000\r\n" + M + b"\r\n"] * 200); r = answer(s)
elif case == "headers":
    s = dial(); push(s, [b"GET / HTTP/1.1\r\n"] + [b"X-A: " + M[:1000] + b"\r\n"] * 200000); r = answer(s)
elif case == "exact":
    for n in (1000, 1001):
        s = dial(); s.sendall(b"POST /post HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % n + M[:n]); r += answer(s) + " "
elif case == "within":   # large, but allowed; then many requests on one connection
    s = dial(); s.sendall(b"POST /post HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % (30 << 20) + M * 30); r = answer(s)
    s = dial(); n = 0
    for i in range(12):
        s.sendall(b"POST /none HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % (4 << 20) + M * 4); n += answer(s) == "HTTP/1.1 404 Not Found"
    r += " %d" % n
elif case == "pipeline":  # more while the first is still being answered
    s = dial(); s.sendall((b"POST /slowpost HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n\r\n" % (8 << 20) + M * 8) * 3)
    d = b""
    while d.count(b"late 8388608") < 3: d += s.recv(65536)
    r = "3 answers"
elif case == "message":
    s = ws("/echo"); push(s, [frame(2, M, False)] + [frame(0, M, False)] * 200); time.sleep(.3)
elif case == "frame":
    s = ws("/echo"); push(s, [b"\x82\xff" + struct.pack(">Q", 200 << 20) + b"\0\0\0\0"] + [M] * 200); time.sleep(.3)
elif case == "smallmessage":
    s = ws("/echo"); s.sendall(frame(1, M[:1000])); r = s.recv(99)[2:].decode(); s.sendall(frame(1, M[:1001])); time.sleep(.3)
elif case == "bigmessage":
    s = ws("/echo"); s.sendall(frame(2, M * 40)); r = s.recv(99)[2:].decode()
elif case == "download":
    open_ = [dial(small=True) for _ in range(3)]
    for s in open_: s.sendall(b"GET /big.bin HTTP/1.1\r\nHost: x\r\n\r\n")
    for _ in range(60):
        for s in open_: s.recv(65536)
        time.sleep(.01)
    s = dial(); s.sendall(b"GET /big.bin HTTP/1.1\r\nHost: x\r\n\r\n"); d = s.recv(65536); n = len(d) - d.index(b"\r\n\r\n") - 4
    while n < 150 << 20: n += len(s.recv(1 << 20))
    r = "%d MB" % (n >> 20)
elif case in ("backlog", "polite", "stream"):
    if case == "stream": s = dial(small=True); s.sendall(b"GET /stream HTTP/1.1\r\nHost: x\r\n\r\n")
    else: s = ws("/flood" if case == "backlog" else "/polite", small=True)
    time.sleep(1.5); s.close(); time.sleep(.3)
elif case == "leave":
    s = ws("/leave", small=True); time.sleep(11.5)
p = peak(); alive = srv.poll() is None
print("%s|%s|%s" % (r.strip(), said(), "alive" if alive else "DEAD"), "peak", p)
PY

check() {   # check <case> <server mode> <plain|tls> <most MB> <expected> <name> [<also expected>]
    [ "$3" = tls ] && [ ! -s "$tmp/cert.pem" ] && return
    local out=$(timeout 60 python3 "$tmp/client.py" "$BIN" "$tmp" "$1" "$2" "$3" 2>&1)
    local mb=${out##* peak }; out=${out% peak *}
    if [[ $out == "$5" || $out == "${7:-$5}" ]] && [ "$mb" -le "$4" ]; then echo "  ok: $6 ($3, $mb MB)"
    else echo "FAIL: $6 ($3): '$out', expected '$5'; peak $mb MB, at most $4"; touch "$tmp/failed"; fi
}
TOO="HTTP/1.1 413 Request Entity Too Large||alive"
for t in plain tls; do      # mostly waiting
    check leave   default $t 90 "|stalled close took seconds|alive" "close() on a peer that does not read" &
    check polite  default $t 60 "|most waiting: true|alive" "bytesToWrite() of a WebSocket nobody reads" &
    check backlog backlog $t 80 "|send() says 0; closed 1008 the peer reads too slowly|alive" "a WebSocket peer over the backlog limit" &
    check stream  default $t 60 "|the client left, write() is false, told true|alive" "stream() to a client that does not read" &
done
check exact   small   plain 60 "HTTP/1.1 200 OK HTTP/1.1 413 Request Entity Too Large||alive" "a limit of 1000 bytes" &
check smallmessage smallmessage plain 60 "got 1000|closed 1009|alive" "a message limit of 1000 bytes" &
check pipeline default plain 200 "3 answers||alive" "requests sent ahead of a late answer" &
check bigmessage nolimit plain 400 "got 41943040||alive" "a 40 MB message without a limit" &
check within  default plain 250 "HTTP/1.1 200 OK 12||alive" "bodies within the limit" &
wait
for t in plain tls; do      # mostly copying
    check body    default $t 190 "$TOO" "200 MB body" &
    check chunks  default $t 190 "$TOO" "200 MB body in chunks" &
    check message default $t 150 "|closed 1009|alive" "200 MB message in fragments" &
    check frame   default $t 150 "|closed 1009|alive" "200 MB message in one frame" &
    check download default $t 90 "150 MB||alive" "three slow downloads and a fast one" &
done
# Qt has a limit of its own for them since 6.11.
check headers default plain 190 "$TOO" "200 MB of headers" "HTTP/1.1 431 Request Header Fields Too Large||alive" &
wait

cat >"$tmp/replies.js" <<'JS'
var N = require("qore:network"), H = require("qore:httpserver"), web = new H.HttpServer(), body = new ArrayBuffer(1 << 20);
web.get("/", function () { return body });
var port = web.listen("127.0.0.1", 0), nam = new N.QNetworkAccessManager(), n = 0, kept = null;
(function next() {
    if (n % 50 === 0) gc();
    if (n++ === 300) {
        var f = new QFile("/proc/self/status"); f.open(QIODevice.ReadOnly);
        var ok = kept.readAll().byteLength === 1 << 20 && kept.statusCode() === 200;
        print(Number(/VmHWM:\s+(\d+)/.exec(f.readAll().toString())[1]) >> 10, ok); return exit(0);
    }
    var r = nam.get(new N.QNetworkRequest("http://127.0.0.1:" + port + "/"));
    r.finished.connect(function () { if (n === 10) kept = r; if (r.error()) print("error"); setTimeout(next, 0) });
})();
JS
out=$(timeout 60 "$BIN" "$tmp/replies.js" 2>&1)
if [ "${out#* }" = true ] && [ "${out% *}" -le 200 ]; then echo "  ok: 300 replies of 1 MB on one manager, a kept one still readable (${out% *} MB)"
else echo "FAIL: finished replies: $out"; touch "$tmp/failed"; fi

[ ! -e "$tmp/failed" ] || exit 1
echo "OK: http limits"
