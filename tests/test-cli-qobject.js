#!/usr/bin/env qorejs
//
// tests/test-cli-qobject.js — cli.qobject backend + singleton set (lib/cli.js
// sequencing step 3b). Wires a live QTimer behind cli.singleton + cli.qobject
// and verifies: schema is reflected from the QMetaObject (types + readOnly),
// print reads live values, set writes through to the real object, external
// mutation shows on the next print, add/remove/set-readOnly fail cleanly, and
// export emits a replayable `set` line. QtCore only — no // requires: directive.
//
// Enum round-trip: Qt enum properties read as their underlying int from JS, but
// schemaOf carries the key names (`values`) with matching ints (`numbers`), so
// the qobject backend maps int<->key: `print` shows the key, `set timerType=...`
// accepts the key and writes the int the WRITE function expects.
var t = require("../lib/test");
var cli = require("../lib/cli");

function find(schema, name) {
    for (var i = 0; i < schema.length; i++) if (schema[i].name === name) return schema[i];
    return null;
}

var timer = new QTimer();
timer.interval = 100;
timer.singleShot = false;

var tree = cli.tree({
    clock: cli.singleton({ backend: cli.qobject(timer) })
});

// ---- reflected schema (open-q #1: backend.schema() = repl.schemaOf) --------

t.run("qobject schema reflected from meta-object", function () {
    var schema = tree.node("/clock").schema;
    t.ok(find(schema, "interval"), "interval present");
    t.ok(find(schema, "singleShot"), "singleShot present");
    t.ok(find(schema, "timerType"), "timerType present");
    t.ok(find(schema, "remainingTime"), "remainingTime present (inherited readable)");
});

t.run("qobject schema types + readOnly correct", function () {
    var schema = tree.node("/clock").schema;
    t.equal(find(schema, "interval").type, "int", "interval is int");
    t.equal(find(schema, "interval").readOnly, false, "interval writable");
    t.equal(find(schema, "singleShot").type, "bool", "singleShot is bool");
    t.equal(find(schema, "remainingTime").readOnly, true, "remainingTime read-only");
    t.equal(find(schema, "timerType").type, "enum", "timerType is enum");
    t.ok(find(schema, "timerType").values.length >= 3, "enum has its keys as values");
});

// ---- read path: print is a LIVE snapshot ----------------------------------

t.run("qobject print reads live values", function () {
    var env = tree.exec("/clock", "print");
    t.equal(env.ok, true, "print ok");
    t.equal(env.items.length, 1, "one row (singleton)");
    t.equal(env.items[0].interval, 100, "interval reflected live");
    t.equal(env.items[0].singleShot, false, "singleShot reflected live");
});

t.run("qobject print tracks external mutation", function () {
    timer.interval = 4321;                       // mutate the real object directly
    var env = tree.exec("/clock", "print");
    t.equal(env.items[0].interval, 4321, "print sees the external change");
});

t.run("qobject enum round-trips by key name", function () {
    var sch = find(tree.node("/clock").schema, "timerType");
    t.ok(sch.values.length >= 3, "enum keys present");
    t.equal(sch.numbers.length, sch.values.length, "numbers aligned with values");
    // print maps the live int -> its key, NOT a bare int. Derive the expected
    // key from the QTimer's actual default (CoarseTimer=1), not a hardcoded name.
    var defKey = sch.values[sch.numbers.indexOf(timer.timerType)];
    var p = tree.exec("/clock", "print");
    t.equal(p.items[0].timerType, defKey, "print shows the enum key, not the int");
    // set by key writes the matching int through to the real QTimer.
    var target = defKey === "PreciseTimer" ? "CoarseTimer" : "PreciseTimer";
    var env = tree.exec("/clock", "set", { params: { timerType: target } });
    t.equal(env.ok, true, "set by key ok");
    t.equal(env.items[0].timerType, target, "echoed back as the key");
    t.equal(timer.timerType, sch.numbers[sch.values.indexOf(target)],
        "wrote the underlying int to the QTimer");
    // An invalid key fails enum validation, not a silent int write.
    var bad = tree.exec("/clock", "set", { params: { timerType: "BogusTimer" } });
    t.equal(bad.ok, false, "unknown enum key rejected");
});

// ---- write path: singleton set writes THROUGH to the real object ----------

t.run("qobject singleton set mutates the real object", function () {
    var env = tree.exec("/clock", "set", { params: { interval: 250, singleShot: true } });
    t.equal(env.ok, true, "set ok");
    t.equal(env.items[0].interval, 250, "echoed interval");
    t.equal(timer.interval, 250, "set wrote through to the QTimer");
    t.equal(timer.singleShot, true, "set wrote singleShot through too");
});

t.run("qobject singleton set via dispatch takes no selector", function () {
    // After cd, `set interval=7` has NO selector — all args are field=value
    // (a resource would grab 'interval=7' as the selector and misparse).
    var d = cli.tree({ clock: cli.singleton({ backend: cli.qobject(new QTimer()) }) });
    d.dispatch("/clock");
    d.dispatch("set interval=7");
    var out = d.dispatch("print");
    t.match(out, /7/, "interval 7 set without a selector");
});

// ---- error path: add/remove/readOnly/unknown ------------------------------

t.run("qobject add -> failure (singleton)", function () {
    var env = tree.exec("/clock", "add", { params: { interval: 1 } });
    t.equal(env.ok, false, "add rejected");
});

t.run("qobject remove -> failure (singleton)", function () {
    var env = tree.exec("/clock", "remove", { selector: "self" });
    t.equal(env.ok, false, "remove rejected");
});

t.run("qobject set readOnly field -> failure", function () {
    var env = tree.exec("/clock", "set", { params: { remainingTime: 99 } });
    t.equal(env.ok, false, "readOnly set rejected");
    t.ok(env.errors.length, "error present");
});

t.run("qobject set unknown field -> failure", function () {
    var env = tree.exec("/clock", "set", { params: { bogon: 1 } });
    t.equal(env.ok, false, "unknown field rejected");
});

// ---- export (singleton emits `set`, skips readOnly) -----------------------

t.run("qobject export emits a set line without readOnly fields", function () {
    timer.objectName = "clk";
    var env = tree.exec("/clock", "export");
    t.equal(env.ok, true, "export ok");
    t.match(env.text, /\/clock set/, "emits a path set line");
    t.match(env.text, /interval=/, "writable field present");
    t.ok(!/remainingTime=/.test(env.text), "readOnly field skipped (not replayable)");
    t.ok(!/active=/.test(env.text), "readOnly active skipped");
});

// ---- node-declared schema wins over reflection (open-q #1: node wins) -----

t.run("qobject node schema overrides reflection", function () {
    var d = cli.tree({
        clock: cli.singleton({
            backend: cli.qobject(new QTimer()),
            schema: { interval: "int" }            // curate a one-field subset
        })
    });
    var schema = d.node("/clock").schema;
    t.equal(schema.length, 1, "only the declared field, not all reflected props");
    t.equal(schema[0].name, "interval", "declared field wins");
});

// ---- non-Qt object: empty schema, no crash --------------------------------

t.run("qobject non-Qt object yields empty schema", function () {
    var d = cli.tree({ x: cli.singleton({ backend: cli.qobject({}) }) });
    t.equal(d.node("/x").schema.length, 0, "plain object has no reflected props");
    var env = d.exec("/x", "print");
    t.equal(env.ok, true, "print still ok on an empty-schema singleton");
});

// ---- change notification (onChanged / core.subscribe) ---------------------
//
// A NOTIFY signal is a direct, same-thread connection, so a JS slot fires
// inline during the emit — synchronously inside the assignment that caused it.
// That lets these run without an event loop. The qobject backend connects each
// notify signal (carried as `notify` by schemaOf), and because a write — CLI
// `set` or a direct JS assignment — both route through Qt's WRITE function
// (which emits NOTIFY), one channel surfaces both.

t.run("schemaOf carries the NOTIFY signal name", function () {
    t.equal(find(tree.node("/clock").schema, "interval").notify, "intervalChanged",
            "interval field reports its notify signal");
});

t.run("subscribe fires for in-band set AND out-of-band assignment alike", function () {
    // QTimer's only writable NOTIFY-bearing prop is `interval` (singleShot has
    // none — schemaOf correctly reports no `notify` for it), so all three writes
    // below hit `intervalChanged`. The point: a CLI `set` and a direct JS
    // assignment both route through Qt's WRITE fn, which emits NOTIFY — one
    // channel surfaces both in-band and out-of-band changes.
    var t3 = new QTimer();
    var d = cli.tree({ clock: cli.singleton({ backend: cli.qobject(t3) }) });
    var hits = 0;
    d.subscribe("/clock", function () { hits++; });
    d.exec("/clock", "set", { params: { interval: 100 } });   // in-band (CLI set)
    t3.interval = 200;                                          // out-of-band (direct JS)
    t3.interval = 300;                                          // out-of-band again
    t.equal(hits, 3, "three notify-emitting writes -> three fires");
});

t.run("unsubscribe stops further notifications", function () {
    var t4 = new QTimer();
    var d = cli.tree({ clock: cli.singleton({ backend: cli.qobject(t4) }) });
    var hits = 0;
    var unsub = d.subscribe("/clock", function () { hits++; });
    t4.interval = 11;
    t.equal(hits, 1, "fired before unsub");
    unsub();
    t4.interval = 22;
    t4.interval = 33;
    t.equal(hits, 1, "no fires after unsubscribe");
});

t.run("multiple subscribers on one node all fire", function () {
    var t5 = new QTimer();
    var d = cli.tree({ clock: cli.singleton({ backend: cli.qobject(t5) }) });
    var a = 0, b = 0;
    var ua = d.subscribe("/clock", function () { a++; });
    d.subscribe("/clock", function () { b++; });
    t5.interval = 7;
    t.equal(a, 1, "first subscriber fired");
    t.equal(b, 1, "second subscriber fired");
    ua();
    t5.interval = 8;
    t.equal(a, 1, "first unsubscribed; no further fire");
    t.equal(b, 2, "second still subscribed; fired again");
});

t.run("subscribe on a no-onChanged backend is a harmless no-op", function () {
    var d = cli.tree({ cfg: cli.resource({ backend: cli.array([{ name: "x" }]), schema: { name: "string" } }) });
    var hits = 0;
    var unsub = d.subscribe("/cfg", function () { hits++; });   // array has no onChanged
    t.equal(typeof unsub, "function", "returns an unsubscribe fn");
    d.exec("/cfg", "set", { selector: "0", params: { name: "y" } });  // in-band; no push
    t.equal(hits, 0, "no out-of-band channel -> no fire");
    unsub();   // must not throw
    t.equal(hits, 0, "still nothing");
});

t.run("subscribe on an unknown path is a harmless no-op", function () {
    var unsub = tree.subscribe("/nope", function () {});
    t.equal(typeof unsub, "function", "returns an unsubscribe fn for a missing node");
    unsub();
});

// Review finding R13-20: it was taken out of the values too, not only of the reflected schema.
t.run("objectName, when the node declares it", function () {
    var tm = new QTimer(), told = 0;
    tm.objectName = "tim";
    var d = cli.tree({ t: cli.singleton({ schema: { objectName: "string", interval: "int" }, backend: cli.qobject(tm) }) });
    t.equal(d.exec("/t", "print").items[0].objectName, "tim", "read");
    d.subscribe("/t", function () { told++; });
    t.equal(d.dispatchOk("/t set objectName=other").ok && tm.objectName, "other", "written");
    t.equal(told, 1, "a change of it is reported");
    t.equal(cli.tree({ t: cli.singleton({ backend: cli.qobject(tm) }) }).node("/t").schema.some(function (f) { return f.name === "objectName"; }),
            false, "not there unless declared");
});

t.summary();
