#!/usr/bin/env bash
# Qore.JLink without a probe (plans/030-global-review.md, R7-7 and R7-16 to R7-21): the
# native transport against helpers/jlink-stub.c, the TCP one against a python peer.
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
CC="$(command -v cc || command -v gcc || true)"
if [ ! -d "$(dirname "$BIN")/qml/Qore/JLink" ]; then echo "SKIP: no Qore.JLink plugin"; exit 0; fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export BIN tmp
fail=0

check() {   # check <name> <expected output> <command>; the stub writes to $tmp/<name>.log
    STUB_LOG="$tmp/$1.log" timeout 40 bash -c "$3" >"$tmp/$1.out" 2>"$tmp/$1.err"; local rc=$?
    { [ $rc = 0 ] && [ "$(cat "$tmp/$1.out")" = "$2" ]; } \
        || { echo "FAIL: $1: exit code $rc"; diff <(echo "$2") "$tmp/$1.out"; head -8 "$tmp/$1.err"; } >"$tmp/$1.fail"
}

cat >"$tmp/rtt.js" <<'JS'
module.exports = {
    RttSession: require("qore:jlink").RttSession,
    log: function (re) {                  // the lines of the stub's log that match
        var f = new QFile(Sys.getenv("STUB_LOG"));
        f.open(QIODevice.ReadOnly);
        return f.readAll().toString().split("\n").filter(function (l) { return re.test(l); });
    },
    session: function (options) {
        var s = new this.RttSession();
        s.warning.connect(function (m) { console.log("warning:", m); });
        s.error.connect(function (m) { console.log("error:", m); });
        console.log("open", s.open(Object.assign({ transport: "jlink", device: "X" }, options)), s.errorString);
        return s;
    }
};
JS
cat >"$tmp/options.js" <<'JS'
var R = require("./rtt.js"), S = R.RttSession;
[{}, { interface: S.JTAG }, { interface: "JTAG" }, { interface: S.SWD, speed: "auto" }, { speed: 1000, serialNumber: 123 },
 { serialNumber: "123", interface: null, speed: undefined, serialNumber2: 1 }].forEach(function (o) { R.session(o).close(); });
console.log(R.log(/interface|speed|select/).join(", "));
[{ interface: "fine" }, { interface: 7 }, { speed: "fast" }, { speed: -1 }, { serialNumber: 999 }, { serialNumber: 3000000000 },
 { serialNumber: "abc" }, { device: "" }, { libraryPath: Sys.getenv("tmp") + "/other.so" }].forEach(function (o) { R.session(o); });
R.session({ libraryPath: Sys.getenv("QOREJS_JLINK_LIB") }).close();
console.log("probe opened", R.log(/^open/).length, "closed", R.log(/^close/).length);
exit(0);
JS
cat >"$tmp/write.js" <<'JS'
var R = require("./rtt.js"), s = R.session({}), c = s.channel(0, 0), line = "0123456789012345678901234567890123456789";
s.channel(3, 3);
setTimeout(function () {                  // the stub knows its room from the first read on
    console.log(c.writeLine(line), c.write("next"), c.write(new Uint8Array([65, 66, 67]).subarray(1)), c.write(""), c.write(5));
}, 50);
setTimeout(function () {
    // The log has one "write 0 [...]" per piece, between the lines of the other calls.
    var pieces = R.log(/^/).join("\n").replace(/^(tick|open|exec.*|interface.*|speed.*)\n/gm, "");
    console.log("pieces", R.log(/^write/).length > 2, "all of it, in order",
                pieces.replace(/\]\nwrite 0 \[/g, "") === "write 0 [" + line + "\nnextBC]\n");
    s.close();
    exit(0);
}, 400);
JS
cat >"$tmp/stuck.js" <<'JS'
var R = require("./rtt.js"), s = R.session({}), c = s.channel(0, 0);
setTimeout(function () {
    console.log(c.writeLine("a command"), c.write(new ArrayBuffer(70000)));
}, 50);
setTimeout(function () { s.close(); exit(0); }, 2400);
JS
cat >"$tmp/failing.js" <<'JS'
var R = require("./rtt.js"), s = R.session({});
s.channel(0); s.channel(5);
setTimeout(function () {
    console.log("still", s.connected);
    s.close();
    s = R.session({});                    // channels stay with their session: a new one
    s.channel(5);
    s.closed.connect(function () { console.log("closed"); exit(0); });
}, 600);
JS
cat >"$tmp/poll.js" <<'JS'
var R = require("./rtt.js"), s = R.session({ pollInterval: 150 });
s.channel(0);
function ticks() { return R.log(/^tick/).length; }
setTimeout(function () {                  // 20 empty polls, and it stayed at 150 ms: 30 of them
    var n = ticks();
    console.log("idle", n >= 25 && n <= 31 ? "slow" : n);
    s.pollInterval = 5;
    setTimeout(function () {
        console.log("faster at once", ticks() - n > 10);
        s.close();
        exit(0);
    }, 200);
}, 4600);
JS
cat >"$tmp/opened.js" <<'JS'
var R = require("./rtt.js"), s = R.session({}), events = [];
s.opened.connect(function () { events.push("opened"); });
s.closed.connect(function () { events.push("closed"); });
s.close();
s.open({ transport: "jlink", device: "X" });
setTimeout(function () { s.close(); console.log(events.join(" ")); exit(0); }, 50);
JS
cat >"$tmp/tcp.py" <<'PY'
# openocd ends: one channel closes, the last lines of the other are still on their way
import os, socket, subprocess, time
lost = 0
def run(k):
    log, shell = socket.socket(), socket.socket()
    for s in (log, shell):
        s.bind(("127.0.0.1", 0)); s.listen()
    js = """var s = new (require("qore:jlink").RttSession)(), got = "";
        s.channel(0); s.channel(1).textReceived.connect(function (t) { got += t; });
        s.error.connect(function (m) { console.log(got.length, m.split(":")[1]); exit(0); });
        s.open({ transport: "tcp", ports: { 0: %d, 1: %d } });""" % (shell.getsockname()[1], log.getsockname()[1])
    p = subprocess.Popen([os.environ["BIN"], "-e", js], stdout=subprocess.PIPE, text=True)
    a, b = shell.accept()[0], log.accept()[0]
    time.sleep(0.15)
    a.close()
    if k % 2: time.sleep(0.05)
    b.sendall(b"fault: last line\n" * 10)
    if k != 5: b.close()                  # 5: it hangs instead, and that is an end too
    return p, b
for p, b in [run(k) for k in range(6)]:
    out = p.communicate(timeout=10)[0].strip()
    if out != "170  channel 0": lost += 1; print(out)
print("runs that lost lines:", lost)
PY

check tcp 'runs that lost lines: 0' 'python3 "$tmp/tcp.py"' &
if [ -n "$CC" ] && "$CC" -shared -fPIC -o "$tmp/stub.so" helpers/jlink-stub.c; then
    export QOREJS_JLINK_LIB="$tmp/stub.so"
    cp "$tmp/stub.so" "$tmp/other.so"
    check options "open true 
open true 
open true 
open true 
open true 
open true 
interface 1, speed 4000, interface 0, speed 4000, interface 0, speed 4000, interface 1, speed 0, select 123, interface 1, speed 1000, select 123, interface 1, speed 4000
open false unknown interface 'fine' (expected 'swd' or 'jtag')
open false unknown interface '7' (expected 'swd' or 'jtag')
open false unknown speed 'fast' (expected kHz or 'auto')
open false unknown speed '-1' (expected kHz or 'auto')
open false no J-Link probe with serial number 999
open false no J-Link probe with serial number 3000000000
open false 'abc' is not a serial number
open false the jlink transport requires a 'device' (e.g. 'NRF52840_XXAA')
open false cannot use $tmp/other.so: this process has already loaded $tmp/stub.so
open true 
probe opened 7 closed 7" '"$BIN" "$tmp/options.js"' &
    check write 'open true 
warning: channel 0: write() expects a string, an ArrayBuffer or a typed array
41 4 2 0 -1
pieces true all of it, in order true' 'STUB_ROOM=15 "$BIN" "$tmp/write.js"' &
    check stuck 'open true 
warning: rtt: channel 0 has more input waiting than the target takes
10 -1
warning: rtt: channel 0 takes no input, 10 bytes dropped' 'STUB_ROOM=0 "$BIN" "$tmp/stuck.js"' &
    check failing 'open true 
warning: rtt: read error -1 on channel 5
still true
open true 
warning: rtt: read error -1 on channel 5
error: RTT read failed 3 times in a row (error -1)
closed' '"$BIN" "$tmp/failing.js"' &
    check poll 'open true 
idle slow
faster at once true' '"$BIN" "$tmp/poll.js"' &
    check opened 'open true 
closed opened closed' '"$BIN" "$tmp/opened.js"' &
else
    echo "note: no C compiler, the parts with a stand-in library left out"
fi
wait
for f in "$tmp"/*.fail; do [ -e "$f" ] && { cat "$f"; fail=1; }; done
[ $fail = 0 ] && echo "test-jlink-binding: OK"
exit $fail
