#!/usr/bin/env qorejs
//
// examples/cli-view.js — step-6 schema-driven TUI projection demo.
//
// Builds a small RouterOS-flavored tree exercising every node kind the
// projection handles: a container, a cli.array RESOURCE with an enum + bool +
// readOnly field, and a cli.qobject SINGLETON (so live push-refresh via a NOTIFY
// signal is demonstrable). Then hands the core to cli.runView, the fullscreen
// sibling of cli.runTui.
//
//   Tab            cycle tree <-> table
//   Up/Down        move (tree) / select row (table)
//   Enter          edit the current row (set form)
//   a              add a row (resource only)
//   r              refresh
//   Ctrl-D / Ctrl-C quit
//
// Push demo: from another terminal run
//   qorejs -e '...'   (or a second qorejs holding `clock`)
// — editing /system/clock in this view updates live because QTimer emits
// intervalChanged on any write.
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
