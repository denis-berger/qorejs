#!/usr/bin/env bash
# requires: network httpserver
# A served document that uses the mouse switches mouse reports on in the terminal of
# its client only (review finding R10-18). The one the server was started from got
# them too, for good: after the server every click there typed characters. The client
# never did: the bytes went out before its handshake. And its terminal is itself again
# when the server is killed.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

python3 - "$BIN" <<'PY'
import json, os, pty, re, signal, socket, struct, sys, time, select

class Child:
    def __init__(self, *args):
        self.seen = b""
        self.pid, self.master = pty.fork()
        if self.pid == 0:
            os.execvp(sys.argv[1], [sys.argv[1], *args])

    def read(self, until, seconds):
        end = time.time() + seconds
        while time.time() < end and not (until and re.search(until, self.seen)):
            if select.select([self.master], [], [], 0.05)[0]:
                try:
                    self.seen += os.read(self.master, 65536)
                except OSError:
                    break
        return until and re.search(until, self.seen)

    def kill(self, sig):
        if self.pid:
            os.kill(self.pid, sig)
            os.waitpid(self.pid, 0)
            self.pid = 0

server = Child("--serve", "fixtures/serve-mouse-app.qml", "tcp://127.0.0.1:0")
viewer = None

def done(message):
    server.kill(signal.SIGTERM)
    if viewer:
        viewer.kill(signal.SIGKILL)
    print(message)
    sys.exit(0 if message == "OK" else 1)

port = server.read(rb"on 127\.0\.0\.1:(\d+)\D", 5)
if not port:
    done("FAIL: the server never announced a port: %r" % server.seen)

client = socket.create_connection(("127.0.0.1", int(port.group(1))))
body = json.dumps({"cols": 80, "rows": 24, "tier": "16"}).encode()
client.sendall(bytes([3]) + struct.pack(">I", len(body)) + body)
client.settimeout(4)
seen = b""
try:
    while b"mouse app" not in seen:
        more = client.recv(65536)
        if not more:
            break
        seen += more
except OSError:
    pass
if b"mouse app" not in seen:
    done("FAIL: the client is not served: %r" % seen)
if b"\x1b[?1002h" not in seen:
    done("FAIL: no mouse reports for the client: %r" % seen)

client.close()
server.read(None, 0.4)
if re.search(rb"\x1b\[\?100[0-6][hl]", server.seen):
    done("FAIL: the terminal of the server got: %r" % server.seen)

viewer = Child("--remote-ui", "tcp://127.0.0.1:" + port.group(1).decode())
if not viewer.read(rb"\x1b\[\?1002h[^$]*mouse app", 5):
    done("FAIL: --remote-ui does not show the app: %r" % viewer.seen)
os.write(viewer.master, b"\x1b[<0;3;1M\x1b[<0;3;1m")
if not viewer.read(rb"clicked 2,0", 5):
    done("FAIL: a click does not get to the app: %r" % viewer.seen)
server.kill(signal.SIGKILL)
if not viewer.read(rb"\x1b\[\?1002l", 5):
    done("FAIL: the terminal of the client still reports the mouse: %r" % viewer.seen)
done("OK")
PY
