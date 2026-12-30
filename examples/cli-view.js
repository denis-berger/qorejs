#!/usr/bin/env qorejs
// The full-screen front-end of the CLI, cli.runView: a tree with a table and a QObject.
//
//   Tab            tree or table
//   Up/Down        move
//   Enter          edit the row
//   a              add a row
//   r              read again
//   Ctrl-D / Ctrl-C quit
var cli = require("../lib/cli");

var interfaces = cli.array([
    { name: "eth0",  type: "ether",    enabled: true,  mtu: 1500,   mac: "aa:bb:cc:00:00:01" },
    { name: "wlan0", type: "wifi",     enabled: false, mtu: 1500,   mac: "aa:bb:cc:00:00:02" },
    { name: "lo",    type: "loopback", enabled: true,  mtu: 65536,  mac: "00:00:00:00:00:00" }
]);

var clock = new QTimer();
clock.interval = 1000;
clock.singleShot = false;

var tree = cli.tree({
    system: {
        interface: cli.resource({
            backend: interfaces,
            schema: {
                name:    { type: "string", required: true },
                type:    { type: "enum", values: ["ether", "wifi", "loopback", "bridge"] },
                enabled: "bool",
                mtu:     "int",
                mac:     { type: "string", readOnly: true }   // shown, not editable
            }
        }),
        clock: cli.singleton({ backend: cli.qobject(clock) })
    }
});

cli.runView(tree, "/system/interface");
