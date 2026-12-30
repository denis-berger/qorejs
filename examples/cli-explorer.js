#!/usr/bin/env qorejs
// A small command tree, with lines as somebody would type them: go to a path, print, filter,
// change, `?`, and JavaScript with `js`. cli-tui.js has a prompt for it.
//
//   qorejs examples/cli-explorer.js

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

// As at the prompt.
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
// `js` has the variables of this script, so `tree` too.
run("js tree.exec('/interface','print').items.length");  // one-shot: read tree from JS
run("js");                                      // enter modal JS mode (prompt flips)
run("(function(t){");                           // multi-line: open brace -> '... ' prompt
run("  return t.exec('/interface','print').items.length;");
run("})(tree)");                                // closed block evals -> count
run(".exit");                                   // return to the CLI
// And what it changes, the CLI has.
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
