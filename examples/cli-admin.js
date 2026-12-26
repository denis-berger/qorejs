#!/usr/bin/env qorejs
// examples/cli-admin.js — the terminal front-ends of examples/wui/admin-tree.js.
//
// One tree, three front-ends; this script hosts two of them, and
// examples/wui/cli-admin.qml (qorejs --serve-web) hosts the third:
//
//   qorejs examples/cli-admin.js                     line CLI (modal shell: ? Tab, cd-like paths)
//   qorejs examples/cli-admin.js --view [path]       fullscreen TUI view (tree + table + forms)
//   qorejs examples/cli-admin.js <cli line...>       one line, then exit — e.g.
//          qorejs examples/cli-admin.js /config/user print
//          qorejs examples/cli-admin.js /config/device restart service=ntp delay=5
//
// The SQLite file (/tmp/qorejs-cli-admin.sqlite, $QORE_ADMIN_DB) is the same
// one the web page uses: add a user here, the browser shows it on its next
// poll. The device-settings object is this process's own (AdminDevice.qml).
var cli = require("../lib/cli");
var admin = require("./wui/admin-tree.js");

var comp = Qt.createComponent("file://" + __dirname + "/wui/AdminDevice.qml");
var device = comp.createObject(null);
if (!device) {
    console.error("AdminDevice.qml:", comp.errorString());
    exit(1);
}
var core = admin.build(cli, {
    db: admin.openDb(Sys.getenv("QORE_ADMIN_DB", "/tmp/qorejs-cli-admin.sqlite")),
    device: device
});

var args = argv.slice(1);
if (args[0] === "--view") {
    cli.runView(core, args[1] || "/system/status", { pollMs: 2000 });
} else if (args.length) {
    // One-shot: the same grammar a human types at the prompt. The shell took the quotes
    // away, quote() puts them back.
    var end = function (out) {
        if (out.text) print(out.text);
        if (out.pending) out.pending.then(end);     // a verb that is not done yet
        else exit(out.ok ? 0 : 1);
    };
    end(core.dispatchOk(args.map(cli.quote).join(" ")));
} else {
    cli.runTui(core);
}
