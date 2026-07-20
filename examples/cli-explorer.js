#!/usr/bin/env qorejs
// examples/cli-explorer.js — hierarchical CLI framework explorer demo.
//
// Builds a small fake RouterOS-style config tree with lib/cli.js and drives it
// with a scripted dispatch sequence: navigation (cd), print (table), where
// filter, and '?' help. Showcases the model/grammar/renderer split — the same
// tree a line CLI, a TUI, and a Wui page project from. Pure JS: no Qt classes,
// no // requires: directive.
//
// Usage: qorejs examples/cli-explorer.js

var cli = require("../lib/cli");

var tree = cli.tree({
    interface: cli.resource({
        schema: {
            name: "string",
            type: ["ethernet", "wireless"],
            running: "bool"
        },
        backend: cli.array([
            { name: "eth0", type: "ethernet", running: true },
            { name: "wlan0", type: "wireless", running: false }
        ])
    }),
    system: {
        identity: cli.singleton({ schema: { name: "string" } })
    }
});

// Print the path-aware prompt, run the line, echo any output — the shape a
// cooked-mode reader or Tui line front-end would produce.
function run(line) {
    console.log(tree.prompt() + line);
    var out = tree.dispatch(line);
    if (out) console.log(out);
}

console.log("qorejs cli explorer — enter a path, 'print' to list, '?' for help");
console.log("---");

run("/interface");                              // cd into the resource (silent nav)
run("print");                                   // table at /interface
run("add name=eth1 type=ethernet running=true"); // CRUD: create
run("print");                                   // now three rows
run("set eth1 running=false");                  // CRUD: update by name
run("find running=false");                      // CRUD: find (sets indices)
run("remove eth1");                             // CRUD: delete
run("print");                                   // back to two rows
run("?");                                       // help: commands + fields here
run("..");                                      // back to /
run("/system/identity print");                  // singleton print (one stub row)

console.log("---");
console.log(tree.prompt() + "(done)");
exit(0);
