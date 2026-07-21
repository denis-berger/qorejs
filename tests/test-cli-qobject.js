#!/usr/bin/env qorejs
//
// tests/test-cli-qobject.js — cli.qobject backend + singleton set (lib/cli.js
// sequencing step 3b). Wires a live QTimer behind cli.singleton + cli.qobject
// and verifies: schema is reflected from the QMetaObject (types + readOnly),
// print reads live values, set writes through to the real object, external
// mutation shows on the next print, add/remove/set-readOnly fail cleanly, and
// export emits a replayable `set` line. QtCore only — no // requires: directive.
//
// v1 note: Qt enum properties read as their int value from JS, so this test
// asserts timerType is reflected as an enum but does NOT round-trip it by key
// name (assigning "CoarseTimer" to a Qt enum prop is not a JS-level conversion).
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

t.summary();
