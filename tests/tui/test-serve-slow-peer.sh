#!/usr/bin/env bash
# requires: network httpserver
# A peer of a serve host that stops reading, while its document keeps changing, is
# dropped; its messages and request bodies are limited too. The host used to keep
# all of it in memory (plans/030-global-review.md, R1-14, R3-9, R3-10).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../../build/qorejs}")"
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

cat >"$tmp/screen.qml" <<'QML'
import QtQml
import Tui
Screen {
    id: root
    property int n: 0
    Timer { interval: 5; running: true; repeat: true; onTriggered: root.n++ }
    Label { wrap: true; text: String.fromCharCode(97 + root.n % 26).repeat(Math.max(1, root.width * root.height - 1)) }
}
QML
cat >"$tmp/device.qml" <<'QML'
import QtQml
QtObject {
    id: root
    property int n: 0
    property string blob: ""
    property string word: ""
    property Timer t: Timer { interval: 10; running: true; repeat: true; onTriggered: { root.n++; root.blob = String(root.n % 10).repeat(200000) } }
}
QML
cat >"$tmp/page.qml" <<'QML'
import QtQml
import Wui
Page {
    id: root
    property int n: 0
    Timer { interval: 10; running: true; repeat: true; onTriggered: root.n++ }
    Text { text: String(root.n % 10).repeat(200000) }
}
QML

cat >"$tmp/peer.py" <<'PY'
import base64, os, re, select, socket, struct, subprocess, sys, time
binary, tmp, kind = sys.argv[1:4]
mode, doc, where, path = {
    "tcp":    ("--serve",       "screen.qml", "tcp://127.0.0.1:0", None),
    "ws":     ("--serve",       "screen.qml", "ws://127.0.0.1:0", "/screen"),
    "state":  ("--serve-state", "device.qml", "127.0.0.1:0", "/device"),
    "web":    ("--serve-web",   "page.qml",   "127.0.0.1:0", "/wui")}[kind]
env = dict(os.environ, QOREJS_MAX_BACKLOG="2", QOREJS_MAX_MESSAGE="1", QOREJS_SERVE_QUIET="1", QOREJS_MDNS="0")
log = open(tmp + "/log." + kind, "w+")
srv = subprocess.Popen([binary, mode, tmp + "/" + doc, where], stdout=log, stderr=log, env=env)
def text(): return open(log.name).read()
def finish(why):
    alive = srv.poll() is None
    peak = int(re.search(r"VmHWM:\s+(\d+)", open("/proc/%d/status" % srv.pid).read())[1]) >> 10 if alive else 0
    srv.terminate(); srv.wait()
    if not why and alive and peak <= LIMIT: print("  ok: %s (%d MB)" % (kind, peak)); sys.exit(0)
    print("FAIL: %s: %s; alive %s, peak %d MB, at most %d" % (kind, why or "memory", alive, peak, LIMIT)); print(text()[-1500:]); sys.exit(1)
LIMIT = 170
end = time.time() + 15
port = None
while not port and time.time() < end:
    m = re.search(r"127\.0\.0\.1:([1-9]\d+)", text()); port = m and int(m[1]); time.sleep(.05)
if not port: finish("no port")
def frame(op, data):
    n = len(data)
    return bytes([0x80 | op]) + (bytes([0x80 | n]) if n < 126 else bytes([0xfe]) + struct.pack(">H", n) if n < 65536 else bytes([0xff]) + struct.pack(">Q", n)) + b"\0\0\0\0" + data
def dial():
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536); s.connect(("127.0.0.1", port)); s.settimeout(10)
    hello = b'{"cols":1000,"rows":400,"tier":"16"}'; hello = b"\x03" + struct.pack(">I", len(hello)) + hello
    if kind == "tcp": s.sendall(hello); return s
    s.sendall(("GET %s HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n" % (path, port, base64.b64encode(os.urandom(16)).decode())).encode())
    head = b""
    while not head.endswith(b"\r\n\r\n"): head += s.recv(1)
    if b" 101 " not in head: finish("no upgrade: %r" % head[:200])
    if kind == "ws": s.sendall(frame(2, hello))
    return s
def count(s, seconds):      # bytes that arrive
    n, t = 0, time.time() + seconds
    while time.time() < t:
        if select.select([s], [], [], .05)[0]:
            b = s.recv(1 << 20)
            if not b: return -1
            n += len(b)
    return n

slow, good = dial(), dial()
dropped, t = False, time.time() + 25
while not dropped and time.time() < t:      # one reads, the other does not
    if count(good, .3) < 0: finish("the peer that reads was dropped too")
    dropped = "dropped" in text()
if not dropped: finish("the peer that does not read was kept")
if count(good, 1) < 100000: finish("the other peer gets nothing more")
if kind in ("state", "web", "ws"):
    s = dial(); t = time.time() + 5; gone = False
    try: s.sendall(frame(1, b"x" * (1 << 20) + b"x"))
    except OSError: gone = True
    while not gone and time.time() < t:
        try: gone = count(s, .2) < 0
        except OSError: gone = True
    if not gone: finish("a message over QOREJS_MAX_MESSAGE was taken")
if kind == "state":
    s = socket.create_connection(("127.0.0.1", port)); s.sendall(b"POST /none HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 70000\r\n\r\n" + b"x" * 70000)
    if b" 413 " not in s.recv(100): finish("a body over 64 kB was taken")
finish("")
PY
for kind in tcp ws state web; do
    timeout 60 python3 "$tmp/peer.py" "$BIN" "$tmp" "$kind" || touch "$tmp/failed" &
done
wait
[ ! -e "$tmp/failed" ] || exit 1
echo "OK: serve slow peer"
