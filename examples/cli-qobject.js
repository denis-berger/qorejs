#!/usr/bin/env qorejs
// A CLI for a QObject: cli.qobject reads its properties for each `print`, and `set` writes them.
// The fields come from the object itself; `schema` on the node would take only some.
//
//   qorejs examples/cli-qobject.js
//
// Here it is a QTimer: interval and singleShot can be set, remainingTime and active not.

var cli = require("../lib/cli");

var clock = new QTimer();
clock.interval = 1000;
clock.singleShot = false;

var tree = cli.tree({
    system: {
        // A singleton: `set` needs no row.
        clock: cli.singleton({ backend: cli.qobject(clock) })
    }
});

// As at the prompt.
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

// Changed elsewhere: the next print has it.
clock.interval = 77;
console.log("(external) clock.interval = 77");
run("print");

run("/system/clock export");                // replayable `set` line (readOnly skipped)
console.log("---");
console.log("clock.interval is now", clock.interval, "(the real object, mutated by the CLI)");
