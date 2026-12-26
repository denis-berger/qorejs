#!/usr/bin/env bash
# requires: httpserver network lognet
# Connections that ask for nothing: they are closed after a while, and however many there
# are, a new client is served. A server without a free file does not spin either
# (plans/030-global-review.md, R15-1, R15-2).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/site"; truncate -s 60M "$tmp/site/big.bin"

cat >"$tmp/web.js" <<'JS'
var H = require("qore:httpserver"), web = new H.HttpServer(), seconds = Number(argv[1]);
if (seconds) web.setKeepAliveTimeout(seconds);
web.get("/", function () { return "hello" });
web.get("/slow", function () { return new Promise(function (ok) { setTimeout(function () { ok("late") }, 2500) }) });
web.post("/post", function (r) { return "got " + r.body.byteLength });
web.serveStatic(argv[2] + "/site", "/");
web.ws("/ws", function (w) { w.message.connect(function (m) { w.send("echo " + m) }) });
print("PORT " + web.listen("127.0.0.1", 0) + " " + web.keepAliveTimeout());
JS
cat >"$tmp/raw.js" <<'JS'
var N = require("qore:network"), srv = new N.QTcpServer(), held = [];
srv.newConnection.connect(function () { var s; while ((s = srv.nextPendingConnection())) held.push(s) });
srv.listen("127.0.0.1", 0);
onSignal("SIGUSR1", function () { held.forEach(function (s) { s.close() }); held = [] });
setInterval(function () { print("held " + held.length) }, 200);
print("PORT " + srv.serverPort() + " -");
JS

cat >"$tmp/log.js" <<'JS'
var N = require("qore:network"), L = require("qore:lognet"), free = new N.QTcpServer(), log = new L.NetworkBackend();
free.listen("127.0.0.1", 0);
log.mode = "listen"; log.host = "127.0.0.1"; log.port = free.serverPort();
free.close();
Log.addBackend(log); log.start();
print("PORT " + log.port + " -");
setInterval(function () { Log.get("x").inf("tick") }, 100);
JS

cat >"$tmp/client.py" <<'PY'
import atexit, base64, os, resource, signal, socket, subprocess, sys, time
binary, tmp, case = sys.argv[1:4]
script, seconds, files = {"files": ("web", "0", 64), "raw": ("raw", "0", 64), "log": ("log", "0", 32), "nolimit": ("web", "-1", 0)}.get(case, ("web", "1", 0))
def fewer():
    if files: resource.setrlimit(resource.RLIMIT_NOFILE, (files, files))
srv = subprocess.Popen([binary, "%s/%s.js" % (tmp, script), seconds, tmp], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, preexec_fn=fewer)
atexit.register(srv.kill)
signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))       # of timeout(1)
port, keep = srv.stdout.readline().split()[1:]
port = int(port)
def dial(timeout=6):
    s = socket.create_connection(("127.0.0.1", port), timeout); return s
def lasted(s):              # until the server closes it
    t = time.time()
    try:
        while s.recv(65536): pass
    except socket.timeout: return "stays"
    except OSError: pass
    return "%d s" % round(time.time() - t)
def ask(s, path="/"):
    s.sendall(b"GET %s HTTP/1.1\r\nHost: x\r\n\r\n" % path.encode()); return s.recv(65536).split(b"\r\n")[-1].decode()
def cpu(): return sum(map(int, open("/proc/%d/stat" % srv.pid).read().split()[13:15])) / os.sysconf("SC_CLK_TCK")
def end(what): srv.kill(); print(what); sys.exit()
if case == "idle": end(lasted(dial()))
elif case == "nolimit": end(keep + " " + lasted(dial(2)))
elif case == "again":       # an answer starts the time anew
    s = dial(); r = ask(s); time.sleep(0.7); r += " " + ask(s); end(r + " " + lasted(s))
elif case == "trickle":     # a byte now and then does not keep the place
    s = dial(); t = time.time()
    try:
        for c in b"GET / HTTP/1.1\r\nX-Filler: " + b"x" * 60: s.sendall(bytes([c])); time.sleep(0.1)
    except OSError: pass
    end("closed" if time.time() - t < 4 else "stays")
elif case == "upload":      # slow, but steady, and longer than the limit
    s = dial(); s.sendall(b"POST /post HTTP/1.1\r\nHost: x\r\nContent-Length: 30000\r\n\r\n")
    for i in range(30): s.sendall(b"x" * 1000); time.sleep(0.08)
    end(s.recv(65536).split(b"\r\n")[-1].decode())
elif case == "handler": end(ask(dial(), "/slow"))
elif case == "unread":      # asks for a file and does not read it
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536); s.connect(("127.0.0.1", port))
    s.sendall(b"GET /big.bin HTTP/1.1\r\nHost: x\r\n\r\n"); time.sleep(3)
    n = 0
    try:
        s.settimeout(3)
        while True:
            b = s.recv(1 << 20)
            if not b: break
            n += len(b)
    except OSError: pass
    end("cut" if n < 60 << 20 else "all of it")
elif case == "ws":
    s = dial(); s.sendall(b"GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n" % base64.b64encode(os.urandom(16)))
    s.recv(65536); time.sleep(2.5); s.sendall(b"\x81\x82\0\0\0\0hi"); end(s.recv(100)[2:].decode())
elif case == "files":       # many more than there are files for
    held = []
    for i in range(300):
        held.append(dial()); time.sleep(0.002)
    a = cpu(); r = [ask(dial()) for i in range(20)]; time.sleep(1)
    end("%d answers, %s" % (r.count("hello"), "idle" if cpu() - a < 0.5 else "busy"))
elif case == "log":
    held = []
    for i in range(60):
        try: held.append(dial(0.3))
        except OSError: pass
    a = cpu(); time.sleep(1.5); busy = cpu() - a
    for s in held: s.close()
    time.sleep(2.5)
    end("%s, then %s" % ("idle" if busy < 0.5 else "busy", "tells" if b"tick" in dial(3).recv(4096) else "deaf"))
elif case == "raw":
    held = []
    for i in range(90):
        try: held.append(dial(0.3))
        except OSError: pass
    a = cpu(); time.sleep(1.5); busy = cpu() - a
    srv.send_signal(signal.SIGUSR1); time.sleep(2.5)
    for s in held: s.close()
    s = dial(); time.sleep(0.6); srv.kill()
    again = int(srv.stdout.read().split()[-1]) > 0
    end("%s, then %s" % ("idle" if busy < 0.5 else "busy", "takes others" if again else "deaf"))
PY

fail=0
check() {   # case, what it says
    got=$(timeout 40 python3 "$tmp/client.py" "$BIN" "$tmp" "$1" 2>&1 | tail -1)
    [ "$got" = "$2" ] || { echo "FAIL: $1: '$got' instead of '$2'"; return 1; }
}
pids=()
while IFS='|' read -r name want; do check "$name" "$want" & pids+=($!); done <<'CASES'
idle|1 s
nolimit|-1 stays
again|hello hello 1 s
trickle|closed
upload|got 30000
handler|late
unread|cut
ws|echo hi
files|20 answers, idle
raw|idle, then takes others
log|idle, then tells
CASES
for p in "${pids[@]}"; do wait "$p" || fail=1; done
[ $fail = 0 ] && echo "http idle: OK"
exit $fail
