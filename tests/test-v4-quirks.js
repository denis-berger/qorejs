#!/usr/bin/env qorejs
// requires: network serial
// The quirks of V4 (plans/014-v4-quirks.md), for the day of another Qt version. Those that are not
// here cannot be tested in a script (#2: it would not load) or are rules for the C++ side.
function fail(m) { console.error("FAIL:", m); exit(1); }
function ok(c, m) { if (!c) fail(m); }

// --- #1: an enum of QProcess, which JsProcess repeats ---
ok(QProcess.NotRunning === 0, "QProcess.NotRunning=" + QProcess.NotRunning);
ok(QProcess.Starting === 1,   "QProcess.Starting=" + QProcess.Starting);
ok(QProcess.Running === 2,    "QProcess.Running=" + QProcess.Running);
console.log("OK: #1 QProcess.ProcessState enum resolves (NotRunning/Starting/Running)");

// --- #1: enums that nobody repeats, and that come from the Qt class alone ---
// The ones repeated for a reason (BindMode, OpenModeFlag, SslProtocol, Operation) are in the
// tests of their classes.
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
    assertEnums(QSettings, "QSettings",
                ["NativeFormat", "IniFormat", "InvalidFormat", "UserScope", "SystemScope", "NoError", "AccessError"]);
    // Of QAbstractSocket, two or three classes up.
    var socketEnums = ["UnconnectedState", "ConnectingState", "ConnectedState", "ClosingState",
                       "HostNotFoundError", "SocketTimeoutError", "SslHandshakeFailedError",
                       "IPv4Protocol", "AnyIPProtocol"];
    assertEnums(net.QTcpSocket, "QTcpSocket", socketEnums);
    assertEnums(net.QUdpSocket, "QUdpSocket", socketEnums);
    assertEnums(net.QSslSocket, "QSslSocket", socketEnums.concat(["VerifyPeer", "AutoVerifyPeer"]));
    assertEnums(ser.QSerialPort, "QSerialPort",
                ["Baud115200", "Data8", "NoParity", "OneStop", "NoFlowControl",
                 "AllDirections", "DeviceNotFoundError", "TimeoutError"]);
    console.log("OK: #1 inherited enums resolve without mirrors (" + checked + " names across QSettings/sockets/serial)");
})();

// --- #10: a QStringList is no Array, but does all that one does ---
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

// --- #37: no object spread; array spread works ---
var objSpreadThrew = false;
try { eval("var z = {...({a:1}), b:2}"); } catch (e) { objSpreadThrew = (e instanceof SyntaxError); }
ok(objSpreadThrew, "#37 object spread should be a SyntaxError on V4");
var arr = eval("[...[1,2], 3]");
ok(arr.length === 3 && arr[2] === 3, "#37 array spread should work (got " + JSON.stringify(arr) + ")");
ok(Object.assign({}, {a:1}, {a:2}).a === 2, "#37 Object.assign fallback should work");
console.log("OK: #37 object spread rejected, array spread + Object.assign work");

// --- #38: `let x;` undoes what a function wrote to x before it ---
// It should be a ReferenceError, and is one with Qt 6.12.1.
var tdz = eval("(function () { function f() { x = 5; } try { f(); } catch (e) { return e.name; } let x; return x; })()");
ok(tdz === undefined || tdz === "ReferenceError", "#38 early write should be wiped by `let x;` or throw (got " + tdz + ")");
// Without the function, and for reading, it is one.
var tdzDirect = eval("(function () { try { x = 5; let x; return 'no throw'; } catch (e) { return e.name; } })()");
ok(tdzDirect === "ReferenceError", "#38 direct write-before-let should throw (got " + tdzDirect + ")");
var tdzRead = eval("(function () { function f() { return x; } try { f(); } catch (e) { return e.name; } let x = 1; return 'no throw'; })()");
ok(tdzRead === "ReferenceError", "#38 closure read-before-let should throw (got " + tdzRead + ")");
console.log("OK: #38 a closure's write before `let`: " + (tdz ? "throws" : "lands, and the declaration resets it"));

// --- #40: null and undefined as a QString ---
// "" with Qt 6.8, "null" and "undefined" with 6.12.
var f40 = new QFile("x");
f40.setFileName(null);
var n40 = f40.fileName();
f40.setFileName(undefined);
var u40 = f40.fileName();
ok((n40 === "" && u40 === "") || (n40 === "null" && u40 === "undefined"),
   "#40 unexpected null/undefined → QString: " + JSON.stringify([n40, u40]));
console.log("OK: #40 null/undefined → QString param gives " + JSON.stringify([n40, u40]));

// --- #41: which files a folder has is read once ---
// Qt 6.8 looks again; with 6.11 a .qml written later is a "File name case mismatch". So generated
// documents go into a new folder.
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

// --- #39: importModule() of a file that was require()d is a TypeError ---
// V4 would crash, so in another process. Also for a module that throws: it was compiled, too.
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

// --- #26: postMessage() sends JSON: functions are lost, a circle is an error ---
ok(JSON.stringify({ fn: function () { return 1; } }) === "{}",
   "#26 function field should be dropped by JSON.stringify");
var cyc = {}; cyc.self = cyc;
var cycThrew = false;
try { JSON.stringify(cyc); } catch (e) { cycThrew = true; }
ok(cycThrew, "#26 circular structure should throw via JSON.stringify");
console.log("OK: #26 postMessage JSON mechanism (fn dropped, circular throws)");

// --- #9: a global variable is one for the whole engine: checked in the timer below ---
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

// --- #3: signalToPromise() gives a list of all arguments, also of none ---
var t = new QTimer();
t.setSingleShot(true);
// For #15.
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
    ok(probeG === 99, "#9 probeG should persist across eval boundary (got " + probeG + ")");
    console.log("OK: #9 global mutation persists across eval boundary (probeG=" + probeG + ")");
    exit(0);
});
t.start(10);
