#!/usr/bin/env qorejs
// Session: what crosses the seam between two engines, and what a session leaves
// behind (plans/030-global-review.md, R2-7 to R2-10, R2-13, R2-15, R2-21, R2-22).
// requires: network

var t = require('../lib/test.js');
var net = require('qore:network');

var dir = new QTemporaryDir();
function file(name, text) {
    var f = new QFile(dir.path() + "/" + name);
    f.open(QIODevice.WriteOnly); f.write(text); f.close();
    return f.fileName();
}
var DOC = file("doc.qml", [
    'import QtQml',
    'QtObject {',
    '    property var any',
    '    property var obj: ({ a: 1, b: { c: [1, 2] } })',
    '    property var list: [1, { z: 2 }]',
    '    property list<int> ints: [1]',
    '    property int n: 0',
    '    readonly property int fixed: 7',
    '    property QtObject child: QtObject {}',
    '    property var fn: function () { return 1 }',
    '    property var dev',
    '    signal sent(var payload, int n)',
    '    function seen() { return JSON.stringify(any) + " " + Array.isArray(any) }',
    '    function echo(v) { return v }',
    '    function send(v) { sent(v, 3) }',
    '    function devName() { return dev ? dev.fileName() : "none" }',
    '    function helper() { return require("./helper.js") + " " + importModule("./helper.mjs").it }',
    '}'].join("\n"));
file("helper.js", 'module.exports = "beside the document"');
file("helper.mjs", 'export var it = "too"');

function session(props) {
    var s = new Session();
    if (!s.load(DOC, props || {})) throw new Error(s.errorString);
    return s;
}

t.run("objects and arrays are copied out", function () {
    var s = session();
    t.deepEqual(s.get("obj"), { a: 1, b: { c: [1, 2] } }, "object");
    t.deepEqual(s.get("list"), [1, { z: 2 }], "array");
    t.ok(Array.isArray(s.get("list")), "... which is an array");
    t.deepEqual(s.invoke("echo", [{ q: [1, [2]] }]), { q: [1, [2]] }, "invoke(): there and back");
    var got = [];
    s.on("sent", function (p, n) { got.push(p, n); });
    s.invoke("send", [[{ k: 1 }]]);
    t.deepEqual(got, [[{ k: 1 }], 3], "signal argument");
    s.destroy();
});

t.run("objects and arrays are copied in", function () {
    var s = session({ any: [1, { x: 2 }], ints: [4, 5], n: "3" });
    t.equal(s.invoke("seen"), '[1,{"x":2}] true', "initial property");
    t.equal(s.get("ints").join(), "4,5", "... of a typed list");
    t.equal(s.get("n"), 3, "... converted");
    t.ok(s.set("any", { x: [1] }), "set() an object");
    t.equal(s.invoke("seen"), '{"x":[1]} false', "... and it is there");
    t.ok(s.set("ints", [7, 8, 9]), "set() a typed list");
    t.equal(s.get("ints").join(), "7,8,9", "... and it is there");
    s.destroy();
});

t.run("setGlobal(): what the whole document reaches", function () {
    file("Single.qml", "pragma Singleton\nimport QtQml\nQtObject { property string seen: typeof cfg + cfg.a[1] + shared.fileName() }");
    file("qmldir", "singleton Single 1.0 Single.qml");
    var doc = file("global.qml", 'import QtQml\nimport "."\nQtObject { property string seen: Single.seen }');
    var s = new Session(), host = new QFile("/x/shared");
    var cfg = { a: [1, 2] };
    t.ok(s.setGlobal("cfg", cfg), "an object");
    cfg.a[1] = 3;
    t.ok(s.setGlobal("shared", host), "a QObject of the host");
    t.equal(s.setGlobal("fn", function () {}), false, "a function is refused");
    t.match(s.errorString, /^fn: .*cannot cross/, "... with a reason");
    t.ok(s.load(doc), "loads: " + s.errorString);
    t.equal(s.get("seen"), "object2/x/shared", "a singleton sees them, the object as a copy");
    t.equal(typeof cfg === "object" && (function () { return this; })().shared, undefined, "the host has no such global");
    s.destroy();
    host.close();
});

t.run("what cannot be copied is refused", function () {
    var s = session();
    t.equal(s.get("fn"), undefined, "a function");
    t.match(s.errorString, /cannot leave/, "... says why");
    t.equal(s.get("child"), undefined, "an object of the session");
    t.ok(!s.set("any", function () {}), "a function into the session");
    t.match(s.errorString, /function cannot cross/, "... says why");
    t.ok(!s.set("any", { a: [function () {}] }), "... nested");
    t.equal(s.invoke("echo", [function () {}]), undefined, "... as an argument");
    var u = new Session();
    t.ok(!u.load(DOC, { any: function () {} }), "... as an initial property");
    u.destroy();
    s.destroy();
});

t.run("set() of an unknown or read-only property", function () {
    var s = session();
    t.ok(!s.set("nosuch", 1), "unknown");
    t.match(s.errorString, /no such property: nosuch/, "... says so");
    t.equal(s.get("nosuch"), undefined, "... and did not create it");
    t.ok(!s.set("fixed", 1), "read-only");
    t.match(s.errorString, /read-only property: fixed/, "... says so");
    t.ok(!s.set("n", "abc"), "wrong type");
    t.match(s.errorString, /not convertible to int/, "... says so");
    s.destroy();
});

t.run("require() and importModule() start at the document", function () {
    var s = session();
    t.equal(s.invoke("helper"), "beside the document too", "both");
    s.destroy();
});

t.run("load() again after a failure", function () {
    var s = new Session();
    t.ok(!s.load(dir.path() + "/nosuch.qml"), "no such document");
    t.ok(!s.loaded, "not loaded");
    t.ok(s.load(DOC), "another one loads: " + s.errorString);
    s.destroy();
});

// --- what is left when a session is gone (it goes with the event loop) ---

var lent = new QFile(dir.path() + "/lent");
lent.open(QIODevice.WriteOnly);
var a = session({ dev: lent }), b = session();
t.ok(b.set("dev", lent), "one object, two sessions");
t.ok(a.get("dev") === lent, "a host object comes back as itself");
a.destroy();

// Three holds on the event loop: a server, a timer and a promise.
var HOLDS = "var srv = new (require('qore:network').QTcpServer)(); srv.listen('127.0.0.1', 0);" +
            "setInterval(function () {}, 1000); signalToPromise(new QTimer(), 'timeout');" +
            "srv.serverPort()";
var holder = new Session();
var port = Number(holder.evaluate(HOLDS));
t.ok(port > 0, "the session's server listens on " + port);
holder.destroy();

// A process whose only session is gone has to end by itself.
var alone = new QProcess();
alone.start(new QFileInfo("/proc/self/exe").canonicalFilePath(),
            ["-e", "var s = new Session(); s.evaluate(argv[1]); s.destroy(); print('done')", HOLDS]);

var gone = session();
gone.invoke("deleteLater");

var threw = session();
threw.on("sent", function () { threw.destroy(); throw "after destroy()"; });
threw.invoke("send", [1]);

setTimeout(function () {
    t.run("one session gone, the other still has the lent object", function () {
        t.equal(b.invoke("devName"), lent.fileName(), "its name");
        b.destroy();
    });
    t.run("a document that deleted itself", function () {
        t.ok(!gone.loaded, "is not loaded");
        t.equal(gone.get("n"), undefined, "cannot be asked");
        t.ok(gone.load(DOC), "another one can be loaded");
        gone.destroy();
    });
    t.run("a session's server is closed with it", function () {
        var again = new net.QTcpServer();
        t.ok(again.listen("127.0.0.1", port), "port " + port + " is free");
        again.close();
    });
}, 100);

setTimeout(function () {
    t.run("a lent object outlives its sessions", function () {
        for (var i = 0; i < 5; i++) gc();
        t.equal(lent.write("still open"), 10, "it is still open");
        lent.close();
    });
    t.run("a process whose only session is gone ends by itself", function () {
        for (var i = 0; i < 50 && alone.state() !== 0 /* NotRunning */; i++)
            alone.waitForFinished(100);
        var ended = alone.state() === 0;
        if (!ended) alone.kill();
        t.ok(ended, "it ended");
        t.equal(alone.exitCode(), 0, "with 0");
    });
    dir.remove();
    t.summary();
}, 250);
