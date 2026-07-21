#!/usr/bin/env qorejs
// examples/cli-tui.js — the hierarchical CLI framework, hosted full-terminal in
// a Tui line front-end (sequencing step 5). Builds the same RouterOS-style tree
// as cli-explorer.js, then hands it to cli.runTui(): instead of a scripted
// dispatch sequence, an interactive InlineRegion prompt lets you navigate (cd
// into a path), `print`, `add`/`set`/`remove`, `?` for help, Tab to complete,
// Up/Down for history, and `js` to drop into a modal JS REPL — all over the
// exact same core the cooked-mode reader drives. Ctrl-D / Ctrl-C quits.
//
// Usage: qorejs examples/cli-tui.js   (needs an interactive terminal)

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
// The InlineRegion now owns the terminal; the event loop runs until Ctrl-D.
