#!/usr/bin/env qorejs
// The command tree of cli-explorer.js with a prompt, cli.runTui(): paths, print, add, set, remove,
// `?`, Tab, Up and Down, and `js` for JavaScript. Ctrl-D ends it.
//
//   qorejs examples/cli-tui.js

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

cli.runTui(tree);
