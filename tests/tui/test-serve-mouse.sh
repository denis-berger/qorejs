#!/usr/bin/env bash
# requires: network httpserver
# A served document that uses the mouse switches its reports on in the terminal of the client,
# not in the one the server was started from. The client's is itself again when the server is
# killed.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
import json, socket
from terminal import *

server = Program("--serve", "fixtures/serve-mouse-app.qml", "tcp://127.0.0.1:0", ready=None)
port = int(server.wait(re.compile(r"on 127\.0\.0\.1:(\d+)\D"))[1])

client = socket.create_connection(("127.0.0.1", port), timeout=5)
hello = json.dumps({"cols": 80, "rows": 24, "tier": "16"}).encode()
client.sendall(bytes([3]) + struct.pack(">I", len(hello)) + hello)
seen = b""
while b"mouse app" not in seen and (more := client.recv(65536)):
    seen += more
server.check(b"mouse app" in seen, "the client is not served: %r" % seen)
server.check(b"\x1b[?1002h" in seen, "no mouse reports for the client: %r" % seen)
client.close()
server.quiet(0.4)
server.check(not re.search(rb"\x1b\[\?100[0-6][hl]", server.raw),
             "mouse reports in the server's terminal")

viewer = Program("--remote-ui", "tcp://127.0.0.1:%d" % port, ready="mouse app")
viewer.check(b"\x1b[?1002h" in viewer.raw, "no mouse reports for --remote-ui")
viewer.send(click(3, 1) + b"\x1b[<0;3;1m")
viewer.wait("clicked 2,0")
server.kill()
while b"\x1b[?1002l" not in viewer.raw:
    viewer.check(viewer.read(5), "the terminal of the client still reports the mouse")
PY
