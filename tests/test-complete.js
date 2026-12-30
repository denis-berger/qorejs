// repl.complete(), what Tab does at the prompt: { start, prefix, common, candidates }.

var t = require("../lib/test");

function has(arr, v) { return arr.indexOf(v) >= 0; }

t.run("global: prefix resolves to a candidate", function () {
    var c = repl.complete("cons", 4);
    t.ok(has(c.candidates, "console"), "console completes 'cons'");
    t.equal(c.prefix, "cons");
    t.equal(c.start, 0);
});

t.run("global: runtime globals are completable", function () {
    t.ok(has(repl.complete("req", 3).candidates, "require"), "require");
    t.ok(has(repl.complete("QFi", 3).candidates, "QFile"), "QFile");
});

t.run("start/prefix respect leading context", function () {
    var c = repl.complete("foo QFi", 7);   // space before the token
    t.equal(c.start, 4);
    t.equal(c.prefix, "QFi");
    t.ok(has(c.candidates, "QFile"));
});

t.run("member: dotted base enumerates its members", function () {
    var c = repl.complete("JSON.pa", 7);
    t.equal(c.candidates.length, 1, "JSON has one member matching 'pa'");
    t.equal(c.candidates[0], "parse");
    t.equal(c.common, "parse");   // single candidate => common is the whole name
    t.equal(c.prefix, "pa");
    t.equal(c.start, 5);
});

t.run("member: empty prefix lists all members", function () {
    var c = repl.complete("JSON.", 5);
    t.ok(has(c.candidates, "parse"));
    t.ok(has(c.candidates, "stringify"));
    t.ok(c.candidates.length >= 2);
});

t.run("common prefix extends beyond what was typed", function () {
    JSON.__cmpA = 1; JSON.__cmpB = 2;   // two members sharing "__cmp"
    var c = repl.complete("JSON.__cm", 9);   // prefix "__cm" -> common "__cmp"
    t.ok(has(c.candidates, "__cmpA"));
    t.ok(has(c.candidates, "__cmpB"));
    t.equal(c.common, "__cmp");
    t.ok(c.common.length > c.prefix.length, "common extends the typed prefix");
    delete JSON.__cmpA; delete JSON.__cmpB;
});

t.run("no candidates for an unknown prefix", function () {
    t.equal(repl.complete("zzqqxx", 6).candidates.length, 0);
});

t.run("bare Tab (empty global prefix) is suppressed", function () {
    t.equal(repl.complete("", 0).candidates.length, 0, "no flood of all globals");
});

t.run("scoped bail: a bracketed base yields no candidates", function () {
    // 'a[0].b' wants member completion of an expression — we don't evaluate
    // arbitrary expressions, so no candidates (and no wrong global fallback).
    t.equal(repl.complete("a[0].b", 5).candidates.length, 0);
});

var chainBase = { file: new QFile("/tmp/qorejs-complete-probe") };

t.run("a chain that starts with an expression yields nothing", function () {
    // "JSON" and "chainBase" are globals, but here they are members of something else.
    ["x().JSON.", "a[0].JSON.", "a?.JSON.", "'a'.chainBase.file.", "x() .JSON."].forEach(function (s) {
        t.equal(repl.complete(s, s.length).candidates.length, 0, s);
    });
    t.ok(has(repl.complete("y = chainBase.file.", 19).candidates, "flush"), "a whole chain still does");
});

t.run("a spread is not a member", function () {
    t.ok(has(repl.complete("[...JSON.", 9).candidates, "parse"), "[...JSON.");
    t.ok(has(repl.complete("[...cons", 8).candidates, "console"), "[...cons");
});

t.run("cursor out of range is clamped", function () {
    var c = repl.complete("cons", 999);   // clamp to end (4)
    t.equal(c.prefix, "cons");
    t.ok(has(c.candidates, "console"));
});

// Wrapped Qt classes/instances expose their API via the meta-object system, not
// as enumerable JS props — complete() recovers the QMetaObject and walks it.

var fileInst = new QFile("/tmp/qorejs-complete-probe");   // top-level var → global

t.run("Qt class: QFile.<TAB> walks the meta-object", function () {
    var c = repl.complete("QFile.clo", 9);   // QFile.close()
    t.ok(has(c.candidates, "close"), "close completes 'clo'");
    t.equal(c.common, "close");
});

t.run("Qt class: QFile.exi -> exists", function () {
    var c = repl.complete("QFile.exi", 9);   // unique prefix → exactly one candidate
    t.equal(c.candidates.length, 1);
    t.equal(c.candidates[0], "exists");
    t.equal(c.common, "exists");
});

t.run("Qt instance: walks metaObject of a new QFile", function () {
    var c = repl.complete("fileInst.flu", 12);   // QFile.flush()
    t.ok(has(c.candidates, "flush"), "flush completes 'flu'");
    t.equal(c.common, "flush");
});

// Signature help — Repl::signature inspects a call site (cursor inside "()")
// and returns { callee, signatures } of matching Qt method overloads.

t.run("signature: fileInst.open(| -> bool open(int)", function () {
    var s = repl.signature("fileInst.open(", 14);
    t.equal(s.callee, "open");
    t.equal(s.signatures.length, 1);
    t.equal(s.signatures[0], "bool open(int)");
});

t.run("signature: innermost call wins when nested", function () {
    // cursor inside read()'s args, which itself sits inside console.log(...)
    var s = repl.signature("console.log(fileInst.read(1", 27);
    t.equal(s.callee, "read");
    t.ok(has(s.signatures, "QByteArray read(qlonglong)"));   // moc: qint64→qlonglong
});

t.run("signature: still inside the call after an arg", function () {
    var s = repl.signature("fileInst.read(123, ", 19);
    t.equal(s.callee, "read");
    t.ok(has(s.signatures, "QByteArray read(qlonglong)"));
});

t.run("signature: class meta-object also resolves", function () {
    t.ok(has(repl.signature("QFile.open(", 11).signatures, "bool open(int)"));
});

t.run("signature: void return type", function () {
    var s = repl.signature("fileInst.close(", 15);
    t.equal(s.callee, "close");
    t.equal(s.signatures.length, 1);
    t.ok(s.signatures[0].indexOf("close()") >= 0);   // "close()" or "void close()"
});

t.run("signature: empty when not inside a call", function () {
    t.equal(repl.signature("fileInst", 8).signatures.length, 0);
    t.equal(repl.signature("fileInst.open()", 15).signatures.length, 0);  // closed
});

t.run("signature: new QFile( -> constructor overloads", function () {
    var s = repl.signature("new QFile(", 10);
    t.equal(s.callee, "QFile");
    t.ok(has(s.signatures, "QFile()"), "default ctor");
    t.ok(has(s.signatures, "QFile(QString)"), "string ctor");
});

t.run("signature: bare class name yields ctors even without new", function () {
    t.ok(has(repl.signature("QFile(", 6).signatures, "QFile(QString)"));
});

t.run("signature: a member of an expression is not looked up as a global", function () {
    ["x().QFile(", "x().fileInst.open(", "a[0].chainBase.file.open("].forEach(function (s) {
        t.equal(repl.signature(s, s.length).signatures.length, 0, s);
    });
    t.ok(has(repl.signature("chainBase.file.open(", 20).signatures, "bool open(int)"), "a whole chain is");
});

t.run("signature: single-ctor class -> one signature", function () {
    var s = repl.signature("new QProcess(", 13);
    t.equal(s.callee, "QProcess");
    t.equal(s.signatures.length, 1);
    t.equal(s.signatures[0], "QProcess()");
});

t.summary();
