#!/usr/bin/env bash
# QSerialPort: a device that goes away while the port is open ends in one error and a
# closed port (plans/030-global-review.md, R8-10). A pty whose
# other end closes stands in for the unplugged adapter.
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
[ -d "$(dirname "$BIN")/qml/Qore/Serial" ] || { echo "SKIP: no Qore.Serial plugin"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

cat >"$tmp/port.js" <<'JS'
var P = require("qore:serial").QSerialPort, p = new P(argv[1]), got = "";
p.open();
p.readyRead.connect(function () {
    while (p.canReadLine()) got += p.readLine().toString().trim() + ";";
    if (got === "one;two;") p.write("read\n");
});
p.errorOccurred.connect(function (e) {
    console.log("error", e === P.ResourceError, p.errorString(), "open", p.isOpen(), "got", got);
});
p.aboutToClose.connect(function () { console.log("closing"); });
p.write(new Uint8Array([114, 101, 97, 100, 121, 10]));      // "ready\n"
setTimeout(function () {
    console.log("open", p.isOpen(), "error", p.error() === P.ResourceError, "write", p.write("x"));
}, 600);
JS
cat >"$tmp/run.py" <<'PY'
import os, pty, select, subprocess, sys, tty

def hear():
    if select.select([peer], [], [], 5)[0]:
        os.read(peer, 99)

peer, slave = pty.openpty()
tty.setraw(peer)
port = subprocess.Popen(sys.argv[1:] + [os.ttyname(slave)], stdout=subprocess.PIPE, text=True)
hear()
os.close(slave)
os.write(peer, b"one\ntwo\n")
hear()                      # hanging up drops what was not read yet
os.close(peer)
try:
    out, _ = port.communicate(timeout=10)
except subprocess.TimeoutExpired:
    port.kill()
    out, _ = port.communicate()
    print("still running")
print(out, end="")
used = os.times()
print("ended", port.returncode, "busy" if used.children_user + used.children_system > 0.4 else "idle")
PY
want='error true Device disappeared from the system open true got one;two;
closing
open false error true write -1
ended 0 idle'
got=$(timeout 20 python3 "$tmp/run.py" "$BIN" "$tmp/port.js" 2>/dev/null)
if [ "$got" = "$want" ]; then echo "PASS: test-serial-hangup"; exit 0; fi
echo "FAIL: test-serial-hangup"; diff <(echo "$want") <(echo "$got"); exit 1
