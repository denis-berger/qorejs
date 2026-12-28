#!/usr/bin/env qorejs
// Session — per-connection engine isolation on the main thread
// (plans/011-tui-terminal-abstraction.md §7.3). A Session is an isolated
// QQmlEngine sharing the host's thread and EventTracker (quirk #22).
//
// Also pins the cross-engine rules the primitive is built around: no QJSValue
// crosses the seam (every accessor returns a plain value), a document's signals
// reach the host only through on(), and destroy() is safe from inside such a
// callback. The cap lives in test-session-cap.sh (it needs an env override).

var t = require('../lib/test.js');

// --- isolation ---------------------------------------------------------------

t.run("two sessions have independent globals", function () {
    var a = new Session();
    var b = new Session();
    t.ok(a.valid, "a valid");
    t.ok(b.valid, "b valid");

    a.evaluate("var X = 1");
    t.equal(a.evaluate("typeof X"), "number", "A sees its own global");
    t.equal(b.evaluate("typeof X"), "undefined", "B does not see A's global");
    t.equal(typeof X, "undefined", "the host does not see A's global");

    a.destroy();
    t.equal(b.evaluate("1 + 1"), "2", "destroying A leaves B working");
    b.destroy();
});

t.run("a session cannot exit the host", function () {
    var s = new Session();
    t.equal(s.evaluate("typeof exit"), "undefined", "no exit global in a session");
    t.equal(s.evaluate("typeof require"), "function", "require IS installed");
    t.equal(s.evaluate("typeof Session"), "function", "sessions nest");
    s.destroy();
});

t.run("evaluateLogged crosses the seam as plain data", function () {
    var s = new Session();
    var r = s.evaluateLogged("console.log('hi'); 40 + 2");
    t.equal(r.result, "42", "result");
    t.match(r.log, /hi/, "log captured in the session, not the host stdout");
    t.ok(s.isComplete("1+1"), "isComplete true for a complete snippet");
    t.ok(!s.isComplete("function f() {"), "isComplete false for an open block");
    var c = s.complete("JSON.pa", 7);
    t.equal(c.prefix, "pa", "complete(): prefix");
    t.ok(c.candidates.join(",").indexOf("parse") >= 0,
         "complete(): candidates arrive as an array");
    s.destroy();
});

// --- documents ---------------------------------------------------------------

t.run("load(): initial properties, get/set/invoke, on()", function () {
    var s = new Session();
    t.ok(s.load("fixtures/session-doc.qml", { n: 3 }), "loaded: " + s.errorString);
    t.ok(s.loaded, "loaded flag");

    t.equal(s.get("n"), 3, "initial property applied before completion");
    t.equal(s.get("seenN"), 3, "…and visible in Component.onCompleted");

    t.ok(s.set("n", 9), "set()");
    t.equal(s.get("n"), 9, "get() after set()");

    var fired = [];
    t.ok(s.on("bumped", function (v, label) { fired.push(v + ":" + label); }),
         "on() found the signal");
    t.ok(!s.on("nosuch", function () {}), "on() reports an unknown signal");

    t.equal(s.invoke("bump", [2]), 11, "invoke() with args returns a value");
    t.deepEqual(fired, ["11:doc"], "the signal reached the host with ALL args");

    t.equal(s.invoke("nosuch"), undefined, "unknown method -> undefined");
    t.match(s.errorString, /no such method/, "…and an errorString");
    s.destroy();
});

t.run("load() failure surfaces errorString", function () {
    var s = new Session();
    t.ok(!s.load("fixtures/does-not-exist.qml"), "load fails");
    t.ok(s.errorString.length > 0, "errorString set");
    s.destroy();
});

t.run("two document sessions do not share state", function () {
    var a = new Session(), b = new Session();
    a.load("fixtures/session-doc.qml", { n: 1 });
    b.load("fixtures/session-doc.qml", { n: 100 });
    a.invoke("bump", [1]);
    t.equal(a.get("n"), 2, "A advanced");
    t.equal(b.get("n"), 100, "B untouched");
    a.destroy();
    b.destroy();
});

// --- lifecycle ---------------------------------------------------------------

t.run("Qt.quit() in a session is the host's decision", function () {
    var s = new Session(), codes = [];
    s.evaluate("Qt.quit()");                      // nobody listens: a warning, and it goes on
    s.quitRequested.connect(function (code) { codes.push(code); if (code === 3) s.destroy(); });
    s.evaluate("Qt.quit()");
    s.evaluate("Qt.exit(3)");
    t.deepEqual(codes, [0, 3], "told, with the code");
    t.equal(s.evaluate("1 + 1"), "2", "and it runs until the event loop deletes it");
});

t.run("rootHas() tells the kind of a document without running it", function () {
    var s = new Session();
    s.evaluate("var ran = []");
    t.ok(s.rootHas("fixtures/session-kind.qml", "kind"), "a property it declares");
    t.ok(s.rootHas("fixtures/session-kind.qml", "objectName"), "one of its type");
    t.ok(!s.rootHas("fixtures/session-kind.qml", "ran"), "one it does not have");
    t.equal(s.errorString, "", "which is no error");
    t.equal(s.evaluate("ran.length"), "0", "nothing of it has run");
    t.ok(!s.loaded, "nor is it loaded");
    t.ok(s.load("fixtures/session-kind.qml"), "it can be: " + s.errorString);
    t.equal(s.evaluate("ran.sort().join()"), "binding,inner,outer", "and then all of it runs");
    t.ok(!s.rootHas("fixtures/no-such.qml", "kind"), "no such document");
    t.match(s.errorString, /no-such\.qml/, "says so");
    s.destroy();
});

t.run("rootDir is where a document's require() looks", function () {
    var s = new Session();
    s.load("fixtures/session-doc.qml");
    t.equal(s.rootDir, new QDir("fixtures").absolutePath(), "the folder of the document");
    s.rootDir = new QDir("../lib").absolutePath();
    t.equal(s.evaluate("typeof require('./test.js').ok"), "function", "or the one the host names");
    s.destroy();
});

t.run("destroy() is idempotent and callable from a signal handler", function () {
    var s = new Session();
    s.load("fixtures/session-doc.qml", { n: 0 });
    var ended = 0;
    s.on("bumped", function () { s.destroy(); s.destroy(); ended++; });
    s.invoke("bump", [1]);
    t.equal(ended, 1, "handler ran once");
    s.destroy();                                  // third call, after teardown began
    t.ok(true, "no crash");
});

t.summary();
