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
// `js` verb (REPL interop): same engine, so this script's `tree` is visible
// from JS and mutations reach back — the RouterOS :put/:for DSL replacement.
run("js tree.exec('/interface','print').items.length");  // one-shot: read tree from JS
run("js");                                      // enter modal JS mode (prompt flips)
run("(function(t){");                           // multi-line: open brace -> '... ' prompt
run("  return t.exec('/interface','print').items.length;");
run("})(tree)");                                // closed block evals -> count
run(".exit");                                   // return to the CLI
// Write direction: a js-driven mutation reaches the CLI — same engine, so the
// tree this script holds is the tree js mutates (RouterOS :put, both ways).
run("js");
run("tree.dispatch('/interface add name=via-js type=ethernet running=true')");
run(".exit");
run("print");                                   // CLI print sees the js-added row
run("remove via-js");                           // tidy up
run("..");                                      // back to /
run("/system/identity print");                  // singleton print (one stub row)

console.log("---");
console.log(tree.prompt() + "(done)");
exit(0);
