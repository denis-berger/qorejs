#!/usr/bin/env qorejs
// The command tree of examples/wui/admin-tree.js in a terminal. examples/wui/cli-admin.qml has it
// in a browser.
//
//   qorejs examples/cli-admin.js                     a prompt (? and Tab)
//   qorejs examples/cli-admin.js --view [path]       full screen: tree, table, forms
//   qorejs examples/cli-admin.js <cli line...>       one line:
//          qorejs examples/cli-admin.js /config/user print
//          qorejs examples/cli-admin.js /config/device restart service=ntp delay=5
//
// The users are in /tmp/qorejs-cli-admin.sqlite or $QORE_ADMIN_DB, the same for the web page.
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
    // The shell took the quotes away, quote() puts them back.
    var end = function (out) {
        if (out.text) print(out.text);
        if (out.pending) out.pending.then(end);     // a verb that is not done yet
        else exit(out.ok ? 0 : 1);
    };
    end(core.dispatchOk(args.map(cli.quote).join(" ")));
} else {
    cli.runTui(core);
}
