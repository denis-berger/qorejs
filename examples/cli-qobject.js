#!/usr/bin/env qorejs
// examples/cli-qobject.js — hierarchical CLI over a LIVE QObject (cli.qobject).
//
// Unlike cli.array (a copy) or cli.sql (a table), cli.qobject is a live VIEW of
// one QObject: `print` reads its current properties each call, `set` writes them
// through to the real object, and a mutation made any other way shows up on the
// next `print`. The schema is REFLECTED from the QObject's Q_PROPERTYs via
// repl.schemaOf — no field list to declare (override by declaring `schema` on
// the node to curate a subset).
//
// Here a QTimer stands in for a tunable "/system clock" singleton (interval /
// singleShot are the writable knobs; remainingTime / active are read-only state
// the framework marks readOnly from the meta-object). Pure JS: no // requires:.
//
// Usage: qorejs examples/cli-qobject.js

var cli = require("../lib/cli");

// The live object the CLI reads/writes — a real QTimer. Wrapping it behind
// cli.qobject means every `set` mutates THIS object, not a snapshot.
var clock = new QTimer();
clock.interval = 1000;
clock.singleShot = false;

var tree = cli.tree({
    system: {
        // singleton + cli.qobject: one-row, schema reflected, `set` has no
        // selector (the node IS the one row — RouterOS singleton semantics).
        clock: cli.singleton({ backend: cli.qobject(clock) })
    }
});

// Print the path-aware prompt, run the line, echo any output.
function run(line) {
    console.log(tree.prompt() + line);
    var out = tree.dispatch(line);
    if (out) console.log(out);
}

console.log("qorejs cli over a live QObject — /system/clock (QTimer)");
console.log("---");

run("/system/clock");                       // cd into the singleton
run("print");                               // live snapshot (reflected schema)
run("set interval=500 singleShot=true");    // write THROUGH to the QTimer
run("print");
run("?");                                   // help: print/set/export + fields

// An out-of-band mutation — the CLI didn't do it, but the next print sees it.
clock.interval = 77;
console.log("(external) clock.interval = 77");
run("print");

run("/system/clock export");                // replayable `set` line (readOnly skipped)
console.log("---");
console.log("clock.interval is now", clock.interval, "(the real object, mutated by the CLI)");
