#!/usr/bin/env bash
# The core bindings: bytes in and out, processes, watchers, timers, settings, hashes and
# the command line (plans/030-global-review.md, R8-7 to R8-24).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export XDG_CONFIG_HOME="$tmp/config"
fail=0
printf '' >"$tmp/empty"

# part [-x <exit code>] [-e <extension>] <name> <expected output>; the script comes on
# stdin. What it writes to stderr counts as output, so an unexpected message fails.
part() {
    local want=0 ext=js
    [ "$1" = -x ] && { want=$2; shift 2; }
    [ "$1" = -e ] && { ext=$2; shift 2; }
    cat >"$tmp/$1.$ext"
    ( timeout 20 "$BIN" "$tmp/$1.$ext" "$tmp" ${3:-} >"$tmp/$1.out" 2>&1 </dev/null; rc=$?
      { [ $rc = "$want" ] && [ "$(cat "$tmp/$1.out")" = "$2" ]; } \
          || { echo "FAIL: $1: exit code $rc"; diff <(echo "$2") "$tmp/$1.out"; } >"$tmp/$1.fail" ) 2>/dev/null &
}

# ---- bytes from a script (R8-7) -------------------------------------------------------
part bytes-in 'QFile 2 2 2 2 TypeError TypeError TypeError "ababababab"
QSaveFile 2 2 2 2 TypeError TypeError TypeError "ababababab"
QTemporaryFile 2 2 2 2 TypeError TypeError TypeError "ababababab"
QProcess 2 2 2 2 TypeError TypeError TypeError "ababababab"
QDataStream 2 2 2 2 TypeError TypeError TypeError "ababababab"
6162 YWI= TypeError
text/plain
"ab" 1' <<'JS'
function tried(fn) { try { return fn(); } catch (e) { return e.name; } }
function all(name, write, text) {
    var r = [new Uint8Array([97, 98]), new Uint8Array([97, 98]).buffer, [97, 98], "ab",
             null, 5, { a: 1 }].map(function (v) { return tried(function () { return write(v); }); });
    write(new Uint8Array([0, 97, 98, 0]).subarray(1, 3));
    console.log(name, r.join(" "), JSON.stringify(text().toString()));
}
function file(path) { var f = new QFile(path); f.open(QIODevice.ReadOnly); return f.readAll(); }
var f = new QFile(argv[1] + "/f"); f.open(QIODevice.WriteOnly);
all("QFile", function (v) { return f.write(v); }, function () { f.close(); return file(argv[1] + "/f"); });
var s = new QSaveFile(argv[1] + "/s"); s.open(QIODevice.WriteOnly);
all("QSaveFile", function (v) { return s.write(v); }, function () { s.commit(); return file(argv[1] + "/s"); });
var t = new QTemporaryFile(argv[1] + "/tXXXXXX"); t.open();
all("QTemporaryFile", function (v) { return t.write(v); }, function () { t.flush(); return file(t.fileName()); });
var p = new QProcess(); p.start("cat", []); p.waitForStarted(5000);
all("QProcess", function (v) { return p.write(v); }, function () {
    p.closeWriteChannel(); p.waitForFinished(5000); return p.readAllStandardOutput(); });
var d = new QDataStream();
all("QDataStream", function (v) { return d.writeBytes(v); }, function () { return d.bytes(); });
console.log(Bytes.toHex(new Uint8Array([97, 98])), Bytes.toBase64([97, 98]),
            tried(function () { return Bytes.toHex(null); }));
console.log(Mime.mimeTypeForData(new Uint8Array([97, 98, 10])).name);
var r = new QDataStream(new Uint8Array([97, 98, 1]));
console.log(JSON.stringify(r.readBytes(2).toString()), r.readUInt8());
exit(0);
JS
# An empty result is an empty buffer, not a detached one (R8-15).
part bytes-out '0 0 0 0 0 0' <<'JS'
var f = new QFile(argv[1] + "/empty"), p = new QProcess(), u = new QTemporaryFile();
f.open(QIODevice.ReadOnly); u.open();
p.start("true", []); p.waitForFinished(5000);
console.log([f.readAll(), f.readLine(), u.readAll(), p.readAllStandardOutput(), Bytes.fromHex(""),
             new QDataStream().bytes()]
    .map(function (b) { return new Uint8Array(b).length; }).join(" "));
exit(0);
JS
if [ -d "$(dirname "$BIN")/qml/Qore/HttpServer" ] && [ -d "$(dirname "$BIN")/qml/Qore/Network" ]; then
part bytes-out-http 'body 0
server 0
client 0' <<'JS'
var { HttpServer, WebSocket } = require("qore:httpserver"), net = require("qore:network");
var s = new HttpServer(), m = new net.QNetworkAccessManager();
s.route("GET", "/", function (r) { return "body " + new Uint8Array(r.body).length; });
s.ws("/ws", function (ws) {
    ws.binaryMessage.connect(function (b) { console.log("server", new Uint8Array(b).length); ws.send(b); });
});
var at = "127.0.0.1:" + s.listen("127.0.0.1", 0);
var r = m.get(new net.QNetworkRequest("http://" + at + "/")), c = new WebSocket();
r.finished.connect(function () { console.log(r.readAll().toString()); c.open("ws://" + at + "/ws"); });
c.connected.connect(function () { c.send(new ArrayBuffer(0)); });
c.binaryMessage.connect(function (b) { console.log("client", new Uint8Array(b).length); exit(0); });
JS
fi
# readBytes() does not make up what is not there (R8-16).
part data-stream '3 true
0 true' <<'JS'
var s = new QDataStream(new Uint8Array([1, 2, 3]).buffer);
console.log(s.readBytes(1000000000).byteLength, s.status() === QDataStream.ReadPastEnd);
console.log(s.readBytes(-1).byteLength, s.atEnd());
exit(0);
JS

# ---- QProcess (R8-9, R8-17, R8-21) ----------------------------------------------------
part dropped-process 'finished 7' <<'JS'
(function () {
    var p = new QProcess();
    p.finished.connect(function (code) { console.log("finished", code); exit(0); });
    p.start("sh", ["-c", "sleep 0.3; exit 7"]);
})();
gc();
setTimeout(gc, 50);
setTimeout(function () { console.log("collected"); exit(0); }, 5000);
JS
# Ends with its session, which must not take the host along.
part process-in-session 'QProcess: Destroyed while process ("sleep") is still running.
left ""' <<'JS'
var s = new Session(), tag = "77." + Sys.pid;
s.evaluate("var p = new QProcess(); p.finished.connect(function () {}); p.start('sleep', ['" + tag + "']); p.waitForStarted()");
setTimeout(function () {
    s.destroy();
    setTimeout(function () {
        var q = new QProcess();
        q.start("pgrep", ["-fx", "sleep " + tag]);
        q.waitForFinished();
        console.log("left", JSON.stringify(q.readAllStandardOutput().toString()));
        exit(0);
    }, 100);
}, 50);
JS
part process 'A=1
true false
line 1 true
rest 4' <<'JS'
function run(env) {
    var p = new QProcess();
    p.setEnvironment(env);
    p.start("/usr/bin/env");
    p.waitForFinished(5000);
    return p.readAllStandardOutput().toString().trim();
}
console.log(run({ A: 1, B: null, C: undefined }));
var p = new QProcess();
p.start("printf", ["line 1\nline"]);
p.waitForFinished(5000);
var first = p.canReadLine(), line = p.readLine().toString().trim();
console.log(first, p.canReadLine());
console.log(line, p.bytesAvailable() === 4);
console.log("rest", p.readAll().byteLength);
exit(0);
JS
part detached 'true yes
true /' <<'JS'
var p = new QProcess(), out = argv[1] + "/detached";
p.setWorkingDirectory("/");
p.setEnvironment({ PATH: "/usr/bin:/bin", SEEN: "yes" });
p.setStandardOutputFile(out);
var pid = p.startDetached("sh", ["-c", "echo $SEEN; pwd; echo end"]);
var n = 0, poll = setInterval(function () {
    var f = new QFile(out), lines = f.open(QIODevice.ReadOnly) ? f.readAll().toString().split("\n") : [];
    if (lines.length < 4 && ++n < 100)
        return;
    clearInterval(poll);
    console.log(pid > 0, lines[0]);
    console.log(p.workingDirectory() === "/", lines[1]);
    exit(0);
}, 20);
JS

# ---- QFileSystemWatcher (R8-11, R8-12) ------------------------------------------------
part dropped-watcher 'changed' <<'JS'
var path = argv[1] + "/watched", f = new QFile(path);
f.open(QIODevice.WriteOnly); f.close();
(function () {
    new QFileSystemWatcher([path]).fileChanged.connect(function () { console.log("changed"); exit(0); });
})();
gc();
setTimeout(gc, 20);
setTimeout(function () { gc(); f.open(QIODevice.WriteOnly); f.write("x"); f.close(); }, 60);
setTimeout(function () { console.log("collected"); exit(0); }, 5000);
JS
# Nothing watched any more: the script ends by itself.
part watched-file-gone 'changed 0' <<'JS'
var path = argv[1] + "/goes", f = new QFile(path);
f.open(QIODevice.WriteOnly); f.close();
var w = new QFileSystemWatcher();
w.addPath(path);
w.fileChanged.connect(function () { console.log("changed", w.files().length); });
setTimeout(function () { f.remove(); }, 20);
JS
part watched-again 'changed changed' <<'JS'
var path = argv[1] + "/replaced", f = new QFile(path), seen = [];
function make() { f.open(QIODevice.WriteOnly); f.close(); }
make();
var w = new QFileSystemWatcher([path]);
w.fileChanged.connect(function () {
    seen.push("changed");
    if (seen.length === 2) { console.log(seen.join(" ")); w.removePath(path); return; }
    make();
    w.addPath(path);
    setTimeout(function () { f.remove(); }, 50);
});
setTimeout(function () { f.remove(); }, 20);
JS

# ---- QTimer: a time there is none does not hold the script (R8-13) --------------------
part timer 'RangeError RangeError RangeError RangeError
true RangeError 50 true' <<'JS'
function tried(fn) { try { fn(); return "started"; } catch (e) { return e.name; } }
var t = new QTimer(), r = new QTimer();
console.log(tried(function () { t.start(-1); }), tried(function () { t.start(3e9); }),
            tried(function () { t.start(NaN); }), tried(function () { t.setInterval(-1); }));
r.start(50);
console.log(r.isActive(), tried(function () { r.interval = -5; }), r.interval, r.isActive());
r.timeout.connect(function () { r.stop(); });
JS

# ---- QSettings, read by another process (R8-8, R8-18) ---------------------------------
part settings '{"port":5,"hosts":["a","b"]}
["x","y"] AQI=
TypeError
Org App true' <<'JS'
if (argv[2] !== "read") {
    var s = new QSettings(argv[1] + "/set.ini", QSettings.IniFormat);
    s.setValue("map", { port: 5, hosts: ["a", "b"] });
    s.setValue("list", ["x", "y"]);
    s.setValue("bytes", new Uint8Array([1, 2]));
    var refused = "stored";
    try { s.setValue("fn", function () {}); } catch (e) { refused = e.name; }
    s.sync();
    var p = new QProcess();
    p.start(QCoreApplicationPath(), [argv[0], argv[1], "read"]);
    p.waitForFinished(10000);
    print_(p.readAllStandardOutput().toString().trim());
    print_(refused);
    var o = new QSettings("Org", "App");
    print_(o.organizationName() + " " + o.applicationName() + " "
           + (o.fileName().indexOf("/Org/App.conf") > 0));
} else {
    var b = new QSettings(argv[1] + "/set.ini", QSettings.IniFormat);
    print_(JSON.stringify({ port: b.value("map").port, hosts: b.value("map").hosts }));
    print_(JSON.stringify(b.value("list")) + " " + Bytes.toBase64(b.value("bytes")));
}
function print_(s) { console.log(s); }
function QCoreApplicationPath() { return new QFileInfo("/proc/self/exe").symLinkTarget(); }
exit(0);
JS

# ---- hashes: an algorithm there is none (R8-14) ---------------------------------------
part hash 'TypeError TypeError TypeError TypeError
TypeError 32' <<'JS'
function tried(fn) { try { return fn(); } catch (e) { return e.name; } }
console.log(tried(function () { return QCryptographicHash.hashHex("a", QCryptographicHash.SHA256); }),
            tried(function () { return QCryptographicHash.hashHex("a", 99); }),
            tried(function () { return new QCryptographicHash("Sha256").result(); }),
            tried(function () { return QMessageAuthenticationCode.hashHex("a", "key", undefined); }));
console.log(tried(function () { new QCryptographicHash(undefined).addData("a"); return "taken"; }),
            QCryptographicHash.hash("a", QCryptographicHash.Sha256).byteLength);
exit(0);
JS

# ---- QCommandLineParser in a callback, and without arguments (R8-19, R8-24) -----------
part parser-args "0 $tmp,extra" extra <<'JS'
var p = new QCommandLineParser();
console.log(p.process() ? 1 : 0, p.positionalArguments().join());
exit(0);
JS
help='function help() { var p = new QCommandLineParser(); p.addVersionOption(); p.process(["x", "--version"]); console.log("went on"); }
'
version=$("$BIN" -e 'var p = new QCommandLineParser(); p.showVersion()')
part parser-timer "$version" <<JS
$help
setInterval(help, 10);
JS
part parser-signal "$version" <<JS
$help
var t = new QTimer(); t.timeout.connect(help); t.start(10);
setInterval(function () {}, 1000);
JS
part parser-promise "$version" <<JS
$help
Promise.resolve().then(help);
setInterval(function () {}, 1000);
JS
part -x 1 parser-error "Unknown option 'nope'.

$("$BIN" -e 'print(new QCommandLineParser().helpText().trim())')" <<'JS'
setInterval(function () { new QCommandLineParser().process(["x", "--nope"]); }, 10);
JS
part -e qml parser-qml "$version" <<'QML'
import QtQml
Timer {
    interval: 10; running: true; repeat: true
    onTriggered: { var p = new QCommandLineParser(); p.addVersionOption(); p.process(["x", "--version"]); console.log("went on") }
}
QML
# At a prompt it is one more thing that did not work.
( printf 'var p = new QCommandLineParser(); p.showVersion()\n1 + 1\n' | timeout 20 "$BIN" -i >"$tmp/repl.out" 2>&1
  grep -q 'session continues' "$tmp/repl.out" && grep -q '\b2$' "$tmp/repl.out" \
      || { echo "FAIL: parser-repl"; cat "$tmp/repl.out"; } >"$tmp/repl.fail" ) &

# ---- small ones (R8-22, R8-23, R8-25) -------------------------------------------------
part xml '{"id":"1","xlink:href":"#a","xml:lang":"en"}' <<'JS'
var r = new QXmlStreamReader('<a xmlns:xlink="u" xml:lang="en" xlink:href="#a" id="1"/>');
r.readNextStartElement();
console.log(JSON.stringify(r.attributes()));
exit(0);
JS
part file-info '0 0 3 false' <<'JS'
var f = new QFile(argv[1] + "/grows"); f.open(QIODevice.WriteOnly);
var i = new QFileInfo(argv[1] + "/grows"), was = i.size();
f.write("abc"); f.close();
var still = i.size();
i.refresh();
var now = i.size();
f.remove(); i.setCaching(false);
console.log(was, still, now, i.exists());
exit(0);
JS
part url 'http://h/p?q false' <<'JS'
var u = new QUrl("http://me:pw@h/p?q");
console.log(u.url(QUrl.RemoveUserInfo), (u.setUrl("http://h/a b", QUrl.StrictMode), u.isValid()));
exit(0);
JS

wait
for f in "$tmp"/*.fail; do [ -s "$f" ] && { cat "$f"; fail=1; }; done
[ "$fail" = 0 ] && echo "PASS: test-core-binding"
exit "$fail"
