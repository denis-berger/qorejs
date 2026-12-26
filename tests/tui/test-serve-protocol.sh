#!/usr/bin/env bash
# requires: network
# The two protocols of `--serve tcp://` from the side of a client that does not make
# it easy (review findings R9-1, R9-11, R9-12, R9-18, R9-23, R9-24): a telnet client
# that has to be asked for its terminal type, names size 0 or 255, sends CR LF, or
# never ends a subnegotiation; a qorejs client on a slow link, taken for telnet at
# first; and one that breaks the protocol.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" --serve fixtures/serve-telnet-app.qml tcp://127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

python3 - "$port" "$srv_pid" <<'PY' || { echo "--- host ---"; cat "$srv_log"; exit 1; }
import json, socket, struct, sys, threading, time

port, pid = int(sys.argv[1]), sys.argv[2]
IAC, DONT, DO, WONT, WILL, SB, IP, SE = 255, 254, 253, 252, 251, 250, 244, 240
ECHO, SGA, TTYPE, NAWS, LINEMODE = 1, 3, 24, 31, 34
failed = []

def check(what, ok, got=b""):
    if not ok:
        failed.append(what)
        print("FAIL:", what, got[-300:])

class Client:
    def __init__(self):
        self.sock = socket.create_connection(("127.0.0.1", port))
        self.seen, self.closed = b"", False
    def send(self, *data):
        self.sock.sendall(b"".join(d if isinstance(d, bytes) else bytes(d) for d in data))
    def reads(self, wanted, secs=4):
        """Reads until `wanted` is there; None: for all of the time."""
        end = time.time() + secs
        while time.time() < end and not (wanted and wanted in self.seen):
            self.sock.settimeout(max(0.01, end - time.time()))
            try:
                more = self.sock.recv(1 << 20)
            except socket.timeout:
                break
            except OSError:
                more = b""
            if not more:
                self.closed = True
                break
            self.seen += more
        return bool(wanted) and wanted in self.seen

def naws(cols, rows):
    size = struct.pack(">HH", cols, rows).replace(b"\xff", b"\xff\xff")
    return bytes([IAC, SB, NAWS]) + size + bytes([IAC, SE])

def terminal_type():
    c = Client()
    c.send([IAC, WILL, TTYPE, IAC, WILL, NAWS])
    check("the terminal type is asked for", c.reads(bytes([IAC, SB, TTYPE, 1, IAC, SE])), c.seen)
    c.send([IAC, SB, TTYPE, 0], b"XTERM-256COLOR", [IAC, SE], naws(90, 30))
    check("the size of the client", c.reads(b"<90x30>"), c.seen)
    check("256 colors", b"38;5;" in c.seen, c.seen)

def answers():
    c = Client()
    c.send([IAC, DO, ECHO, IAC, DO, SGA, IAC, DO, LINEMODE], naws(80, 24))
    c.reads(b"<80x24>")
    check("an option nobody offered is refused", bytes([IAC, WONT, LINEMODE]) in c.seen, c.seen)
    check("our offer is made once and not taken back",
          c.seen.count(bytes([IAC, WILL, ECHO])) == 1 and bytes([IAC, WONT, ECHO]) not in c.seen
          and bytes([IAC, WONT, SGA]) not in c.seen, c.seen)

def sizes():
    c = Client()
    c.send(naws(255, 40))
    check("a size with a 255 in it", c.reads(b"<255x40>"), c.seen)
    d = Client()
    d.send(naws(0, 0))
    check("a size the client does not know", d.reads(b"<80x24>", 1.0), d.seen)

def keys():
    c = Client()
    c.send(naws(80, 24))
    c.reads(b"[]")
    c.send(b"a\r\nb\r\0c\rd\ne")
    check("Enter is one key", c.reads("[aEbEcEdJe]".encode()), c.seen)
    for b in b"f" + bytes([IAC, DONT, LINEMODE]) + naws(70, 20) + b"\r\ng":
        c.send([b])
        time.sleep(0.005)
    check("byte by byte", c.reads(b"fEg]") and b"<70x20>" in c.seen, c.seen)
    c.send([IAC, IP])
    c.reads(None, 2)
    check("an interrupt is Ctrl-C", c.closed)

def typed_at_once():
    c = Client()
    c.send(b"hi")            # a client that does not open the negotiation
    check("keys before the negotiation", c.reads(bytes([IAC, DO, NAWS])), c.seen)
    c.send(naws(66, 20))
    check("do not end the session", c.reads(b"<66x20>"), c.seen)

def most_memory():
    return int(next(l for l in open("/proc/%s/status" % pid) if l.startswith("VmHWM")).split()[1])

def endless_subnegotiation():
    c = Client()
    c.send(naws(80, 24))
    c.reads(b"[]")
    before = most_memory()
    c.send([IAC, SB, TTYPE, 0])
    for _ in range(640):
        c.send(b"x" * 65536)
    c.send([IAC, SE], b"y")
    check("the host goes on after 40 MB", c.reads(b"[y]", 8), c.seen)
    grown = most_memory() - before
    check("a subnegotiation that does not end is not kept", grown < 16000, b"%d kB" % grown)

def frame(kind, body):
    return bytes([kind]) + struct.pack(">I", len(body)) + body

def slow_client():
    c = Client()
    time.sleep(1.3)
    c.send(frame(3, json.dumps({"cols": 77, "rows": 21, "tier": "truecolor"}).encode()))
    check("a handshake after more than a second", c.reads(b"<77x21>"), c.seen)
    c.send(frame(1, b"k"))
    check("and its keys", c.reads(b"[k]"), c.seen)
    check("in its colors", b"38;2;95;175;135" in c.seen, c.seen)

def broken_client():
    c = Client()
    c.send(frame(3, json.dumps({"cols": 60, "rows": 20, "tier": "16"}).encode()))
    c.reads(b"<60x20>")
    c.send(frame(9, b"?"), frame(1, b"zzz"))
    c.reads(None, 3)
    check("a frame of no known type ends the session", c.closed, c.seen)
    check("and what follows does nothing", b"[z" not in c.seen, c.seen)

quick = [threading.Thread(target=f) for f in
         (terminal_type, answers, sizes, keys, typed_at_once, slow_client, broken_client)]
for t in quick: t.start()
for t in quick: t.join()
endless_subnegotiation()     # alone, it measures the memory of the host
sys.exit(1 if failed else 0)
PY

kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: the host died"; cat "$srv_log"; exit 1; }
echo "OK"
