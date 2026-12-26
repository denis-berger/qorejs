#!/usr/bin/env qorejs
// requires: network serial
// Regression for the v4-quirks audit (plans/014-v4-quirks.md). Pins the
// observable contracts of quirks re-verified on Qt 6.8.2 so a Qt bump
// re-checks them. Probe classes are NOT shipped — assertions ride on live
// bindings:
//
//   #1  inherited Q_ENUM resolution   → QProcess.ProcessState values (JsProcess
//                                     inherits QProcess and mirrors it; asserts
//                                     the contract either path backs) PLUS the
//                                     socket/serial/settings wrappers, whose
//                                     hand-written mirrors were REMOVED so they
//                                     resolve inheritance-only (BindMode /
//                                     OpenModeFlag / SslProtocol / Operation
//                                     stay mirrored and are left to their
//                                     binding tests)
//   #3  multi-arg signal handlers     → signalToPromise resolves with the FULL
//                                     arg list (Array), not just the first arg
//   #10 QStringList from Q_INVOKABLE  → array-like (length/forEach) but NOT a
//                                     real Array (Array.isArray false); slice
//                                     converts it
//   #15 QTimer.start() 0-arg overload → both start(int) and start() fire
//   #9  global mutation reaches engine global  → (function(){return this})().X
//                                     persists across an eval boundary
//   #32 V4 has no globalThis          → typeof globalThis === "undefined"
//   #26 Worker postMessage JSON-serializes → functions dropped, circular throws
//                                     (asserted via the JSON.stringify mechanism)
//   #38 no TDZ for closure writes     → closure write-before-let is reset by
//                                     the declaration; direct write/read throw
//   #40 null/undefined → QString param → "" (6.8) or "null"/"undefined" (6.12)
//   #44 null QByteArray → detached ArrayBuffer → what bindings return is usable
//   #41 type-loader directory cache   → late-written .qml in a loaded dir
//                                     loads (6.8) or "case mismatch" (6.12)
//
// #2 (async/await rejected) is self-evident — any `async`/`await` source fails
// to parse, so it can't live in a `.js` test. #12/#13/#16/#20 are C++
// wrapper-authoring constraints (const-ref param, property/method shadow, raw
// QObject* method visibility, inherited-slot surfacing) verified by the
// throwaway probes documented in plans/014-v4-quirks.md; mirrored/forwarder
// bindings are the safety net, so no permanent JS fixture. #17 (swallowed
// `.then` throws) is a discipline rule, not an assertable contract.
function fail(m) { console.error("FAIL:", m); exit(1); }
function ok(c, m) { if (!c) fail(m); }

// --- #1: QProcess.ProcessState values resolve through JsProcess ---
// JsProcess subclasses QProcess (Q_ENUMs ProcessState) and mirrors it. If
// both paths ever stopped surfacing the enum, these go undefined.
ok(QProcess.NotRunning === 0, "QProcess.NotRunning=" + QProcess.NotRunning);
ok(QProcess.Starting === 1,   "QProcess.Starting=" + QProcess.Starting);
ok(QProcess.Running === 2,    "QProcess.Running=" + QProcess.Running);
console.log("OK: #1 QProcess.ProcessState enum resolves (NotRunning/Starting/Running)");

// --- #1 (cont.): inherited Q_ENUMs reach JS WITHOUT a hand-written mirror ---
// The socket/serial/settings wrappers subclass their Qt base and used to
// re-declare its enums verbatim. That mirror was removed (the audit found it
// load-bearing only where there is NO inheritance or NO Q_ENUM at all). These
// assertions guard the inheritance path directly: if a Qt bump broke it, the
// names below go `undefined`. The names still mirrored (BindMode on the
// sockets, OpenModeFlag on serial, SslProtocol on SSL, Operation on NAM) are
// NOT asserted here — those are load-bearing for a reason and covered by the
// binding tests.
(function () {
    var net = require('qore:network');
    var ser = require('qore:serial');
    var checked = 0;
    function assertEnums(host, label, names) {
        for (var i = 0; i < names.length; ++i) {
            ok(typeof host[names[i]] === "number",
               label + "." + names[i] + " should resolve via inheritance (got " + typeof host[names[i]] + ")");
            ++checked;
        }
    }
    // QSettings subclasses QSettings — Format/Scope/Status are its own Q_ENUMs.
    assertEnums(QSettings, "QSettings",
                ["NativeFormat", "IniFormat", "InvalidFormat", "UserScope", "SystemScope", "NoError", "AccessError"]);
    // QAbstractSocket's Q_ENUMs, inherited via QTcpSocket/QUdpSocket (2 hops),
    // and via QSslSocket (3 hops). The UDP mirror had omitted two of these —
    // inheritance restores the full set.
    var socketEnums = ["UnconnectedState", "ConnectingState", "ConnectedState", "ClosingState",
                       "HostNotFoundError", "SocketTimeoutError", "SslHandshakeFailedError",
                       "IPv4Protocol", "AnyIPProtocol"];
    assertEnums(net.QTcpSocket, "QTcpSocket", socketEnums);
    assertEnums(net.QUdpSocket, "QUdpSocket", socketEnums);
    assertEnums(net.QSslSocket, "QSslSocket", socketEnums.concat(["VerifyPeer", "AutoVerifyPeer"]));
    // QSerialPort's Q_ENUMs + the Q_FLAG'd Direction, inherited via JsSerialPort.
    assertEnums(ser.QSerialPort, "QSerialPort",
                ["Baud115200", "Data8", "NoParity", "OneStop", "NoFlowControl",
                 "AllDirections", "DeviceNotFoundError", "TimeoutError"]);
    console.log("OK: #1 inherited enums resolve without mirrors (" + checked + " names across QSettings/sockets/serial)");
})();

// --- #10: QStringList is NOT Array.isArray, but has the full Array API ---
var locs = QStandardPaths.standardLocations(QStandardPaths.DesktopLocation);
ok(typeof locs.length === "number", "#10 length is a number");
ok(Array.isArray(locs) === false, "#10 QStringList should NOT be Array (got true)");
ok(typeof locs.forEach === "function", "#10 QStringList should have forEach");
ok(typeof locs.map === "function" && typeof locs.filter === "function",
   "#10 QStringList should have map/filter");
ok(typeof locs.join === "function" && typeof locs.indexOf === "function",
   "#10 QStringList should have join/indexOf");
var mapped = locs.map(function (s) { return s.length; });
ok(Array.isArray(mapped) === true, "#10 .map() should return a real Array");
console.log("OK: #10 QStringList has full Array API (not Array.isArray, length=" + locs.length + ")");

// --- #37: object spread is a SyntaxError; array spread works ---
// Probed via eval so the parse failure is catchable. If a Qt bump makes
// object spread parse, the quirk (and plans/020-wui.md §6.4) can be retired.
var objSpreadThrew = false;
try { eval("var z = {...({a:1}), b:2}"); } catch (e) { objSpreadThrew = (e instanceof SyntaxError); }
ok(objSpreadThrew, "#37 object spread should be a SyntaxError on V4");
var arr = eval("[...[1,2], 3]");
ok(arr.length === 3 && arr[2] === 3, "#37 array spread should work (got " + JSON.stringify(arr) + ")");
ok(Object.assign({}, {a:1}, {a:2}).a === 2, "#37 Object.assign fallback should work");
console.log("OK: #37 object spread rejected, array spread + Object.assign work");

// --- #38: no temporal dead zone; a later `let x;` resets an early write ---
// Spec: the early write throws ReferenceError. V4 only warns at compile time,
// lets the write land, then the declaration re-initializes x to undefined.
var tdz = eval("(function () { function f() { x = 5; } f(); let x; return x; })()");
ok(tdz === undefined, "#38 early write should be wiped by `let x;` (got " + tdz + ")");
// The hole is only a write from a nested function: a direct write-before-let
// and a closure READ both throw as the spec says.
var tdzDirect = eval("(function () { try { x = 5; let x; return 'no throw'; } catch (e) { return e.name; } })()");
ok(tdzDirect === "ReferenceError", "#38 direct write-before-let should throw (got " + tdzDirect + ")");
var tdzRead = eval("(function () { function f() { return x; } try { f(); } catch (e) { return e.name; } let x = 1; return 'no throw'; })()");
ok(tdzRead === "ReferenceError", "#38 closure read-before-let should throw (got " + tdzRead + ")");
console.log("OK: #38 no TDZ for closure writes — write-before-let lands, declaration resets it");

// --- #40: null/undefined into a QString param of a Q_INVOKABLE ---
// Qt 6.8 passes "" for both; Qt 6.12 passes "null" / "undefined" (ToString).
// Either is a known state — anything else means it moved again.
var f40 = new QFile("x");
f40.setFileName(null);
var n40 = f40.fileName();
f40.setFileName(undefined);
var u40 = f40.fileName();
ok((n40 === "" && u40 === "") || (n40 === "null" && u40 === "undefined"),
   "#40 unexpected null/undefined → QString: " + JSON.stringify([n40, u40]));
console.log("OK: #40 null/undefined → QString param gives " + JSON.stringify([n40, u40]));

// --- #41: the type loader caches a directory listing on first load ---
// Qt 6.8 re-checks the disk; Qt 6.11 trusts the cache, so a .qml written into
// a directory AFTER another document there was loaded fails to load with
// "File name case mismatch". Load generated documents from a fresh directory.
(function () {
    var tmp41 = new QTemporaryDir();
    function put(name) {
        var f = new QFile(tmp41.path() + "/" + name);
        f.open(QIODevice.WriteOnly); f.write("import QtQml\nQtObject {}\n"); f.close();
    }
    put("A.qml");
    var a41 = Qt.createComponent("file://" + tmp41.path() + "/A.qml");
    ok(a41.status === 1, "#41 first document should load: " + a41.errorString());
    put("B.qml");
    var b41 = Qt.createComponent("file://" + tmp41.path() + "/B.qml");
    var err41 = b41.status === 3 ? b41.errorString() : "";
    ok(b41.status === 1 || err41.indexOf("File name case mismatch") >= 0,
       "#41 unexpected late-written document outcome: status " + b41.status + " " + err41);
    console.log("OK: #41 late-written document in a loaded dir " +
                (b41.status === 1 ? "loads (no stale dir cache)" : "fails: stale dir cache"));
})();

// --- #39: importModule() of a file already require()d crashes V4 ---
// qorejs's ModuleLoader refuses that order with a TypeError (the raw V4 crash
// is no longer reachable from JS). Out of process, so a regressed guard
// shows up as a crash instead of taking this suite down. Two compile paths:
// a clean module, and one whose body throws (never cached, still compiled).
(function () {
    var dir = (Sys.getenv("TMPDIR") || "/tmp") + "/qorejs-quirk39-" + Sys.pid;
    new QDir().mkpath(dir);
    function put(name, text) {
        var f = new QFile(dir + "/" + name);
        f.open(QIODevice.WriteOnly); f.write(text); f.close();
    }
    put("a.js", "module.exports = 1;\n");
    put("t.js", "module.exports = 1; throw new Error('boom');\n");
    put("m.js", [
        "var r = [];",
        "require('./a');",
        "try { importModule('./a.js'); r.push('no-throw'); }",
        "catch (e) { r.push(e instanceof TypeError && String(e).indexOf('#39') >= 0); }",
        "try { require('./t'); } catch (e) {}",
        "try { importModule('./t.js'); r.push('no-throw'); }",
        "catch (e) { r.push(e instanceof TypeError); }",
        "console.log(JSON.stringify(r));"
    ].join("\n") + "\n");
    var p = new QProcess();
    p.start("/proc/self/exe", [dir + "/m.js"]);
    p.waitForFinished(10000);
    var out = p.readAllStandardOutput().toString().trim();
    var crashed = p.exitStatus() === QProcess.CrashExit;
    new QDir(dir).removeRecursively();
    ok(!crashed, "#39 guard: require() then importModule() must not crash");
    ok(out === "[true,true]", "#39 guard: both orders refused with a TypeError (got " + out + ")");
    console.log("OK: #39 require() then importModule() is refused with a TypeError (V4 would crash)");
})();

// --- #32: V4 has no globalThis ---
ok(typeof globalThis === "undefined", "#32 globalThis should be undefined (got " + typeof globalThis + ")");
console.log("OK: #32 globalThis is undefined");

// --- #26: Worker postMessage JSON-serializes (assert the mechanism) ---
// Functions are silently dropped (not an error); circular structures throw.
ok(JSON.stringify({ fn: function () { return 1; } }) === "{}",
   "#26 function field should be dropped by JSON.stringify");
var cyc = {}; cyc.self = cyc;
var cycThrew = false;
try { JSON.stringify(cyc); } catch (e) { cycThrew = true; }
ok(cycThrew, "#26 circular structure should throw via JSON.stringify");
console.log("OK: #26 postMessage JSON mechanism (fn dropped, circular throws)");

// --- #9: global mutation reaches the engine global (verified across an eval
// boundary in the async tail below). Set now via the fn-this global; assert
// the bare read persists into the setTimeout callback. ---
(function () { return this; })().probeG = 99;
console.log("OK: #9 set probeG via fn-this global (persistence checked in async tail)");

// --- #15: both QTimer.start(int) and start() fire ---
var fired = {};
function check15() {
    ok(fired.one === true, "#15 start(5) should fire");
    ok(fired.zero === true, "#15 start() should fire");
    console.log("OK: #15 QTimer.start(int) and start() both fire");
}

// --- #43: a trailing undefined does not count when an overload is chosen ---
var t43 = new QTimer();
t43.interval = 4321;
t43.start(undefined);
ok(t43.interval === 4321, "#43 start(undefined) should run start(), interval is " + t43.interval);
t43.stop();
console.log("OK: #43 start(undefined) is start()");

// --- #44: a null QByteArray is a detached buffer; what a binding returns is not ---
var f44 = new QTemporaryFile();
f44.open();
[f44.readAll(), f44.readLine(), Bytes.fromHex("")].forEach(function (b, i) {
    var n = -1;
    try { n = new Uint8Array(b).length; } catch (e) { n = "" + e; }
    ok(n === 0, "#44 empty result " + i + " should be an empty buffer, got " + n);
});
console.log("OK: #44 an empty QByteArray result is a usable buffer");

// --- #3: signalToPromise resolves with the arg LIST (multi-arg works) ---
// Pins the quirk-#3 refutation: a .connect(fn) handler receives all signal
// args, and signalToPromise slices `arguments` into the resolved Array. A
// zero-arg signal (QTimer.timeout) resolves to an empty Array — NOT
// undefined/null/single-value — proving the array contract the multi-arg
// path depends on.
var t = new QTimer();
t.setSingleShot(true);
// #15 probe timers — fire alongside the #3 signalToPromise timer.
var a = new QTimer(); a.setSingleShot(true);
a.timeout.connect(function () { fired.one = true; });
a.start(5);
var b = new QTimer(); b.setSingleShot(true); b.setInterval(5);
b.timeout.connect(function () { fired.zero = true; });
b.start();

signalToPromise(t, "timeout").then(function (args) {
    ok(Object.prototype.toString.call(args) === "[object Array]",
       "#3 signalToPromise did not resolve with an Array: " + JSON.stringify(args));
    ok(args.length === 0,
       "#3 timeout (0-arg) resolved with " + args.length + " args");
    console.log("OK: #3 signalToPromise resolves with arg Array (length " + args.length + ")");
    check15();
    // #9: the global set in the top-level evaluate must persist into this
    // callback (a separate eval entry) — refutes "doesn't mutate engine global".
    ok(probeG === 99, "#9 probeG should persist across eval boundary (got " + probeG + ")");
    console.log("OK: #9 global mutation persists across eval boundary (probeG=" + probeG + ")");
    exit(0);
});
t.start(10);
