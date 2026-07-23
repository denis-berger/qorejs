#!/usr/bin/env qorejs
//
// tests/fixtures/cli-view-headless.js — headless regression test for
// lib/cli-view.qml (the schema-driven TUI projection). Drives the Screen
// directly via its host-facing functions and reads state back, so the
// assertions are deterministic (no pty, no ANSI scraping). Covers the two
// step-6 follow-up fixes:
//
//   #1 push/manual refresh PRESERVES the table cursor. Old code did
//      `tbl.currentIndex = 0` on every refresh, so a live NOTIFY (or `r`)
//      snapped the selection back to row 0 mid-browse.
//   #2 a `set` submits only DIRTY fields. Old code re-sent the whole pre-filled
//      row, re-firing NOTIFY on every untouched qobject prop and clobbering a
//      concurrent edit to a field the user never touched.
//
// Run under QOREJS_TTY=buffer (the wrapper test-cli-view-headless.sh sets it) so
// the Screen renders into the buffer test double, not stdout. No input is sent:
// everything is function calls + property reads.
//
// Note: createObject marshals the `core` init value through QVariant, so the
// Screen holds a COPY of the core object (not the same reference). The exec spy
// is therefore installed BEFORE createObject, so the copy captures it.
var cli = require(__dirname + "/../../lib/cli");

var ifaces = cli.array([
    { name: "eth0",  type: "ether",    enabled: true,  mtu: 1500,  mac: "aa:bb:cc:00:00:01" },
    { name: "wlan0", type: "wifi",     enabled: false, mtu: 1500,  mac: "aa:bb:cc:00:00:02" },
    { name: "lo",    type: "loopback", enabled: true,  mtu: 65536, mac: "00:00:00:00:00:00" }
]);
var tree = cli.tree({
    system: {
        interface: cli.resource({
            backend: ifaces,
            schema: {
                name:    { type: "string", required: true },
                type:    { type: "enum", values: ["ether", "wifi", "loopback", "bridge"] },
                enabled: "bool",
                mtu:     "int",
                mac:     { type: "string", readOnly: true }
            }
        })
    }
});

// Spy on the core's set verb BEFORE the Screen copies it (see header note).
var origExec = tree.exec;
var setPatch = null;
tree.exec = function (path, verb, opts) {
    if (verb === "set") setPatch = Object.assign({}, (opts && opts.params) || {});
    return origExec.call(tree, path, verb, opts);
};

var url = "file://" + __dirname + "/../../lib/cli-view.qml";
var comp = Qt.createComponent(url);
if (comp.status !== 1) {           // Component.Ready = 1
    console.error("load failed: " + comp.errorString());
    exit(1);
}
var screen = comp.createObject(null, { core: tree, startPath: "/system/interface", pollMs: 0 });
if (!screen) { console.error("createObject failed"); exit(1); }

// Pin the loop (quirk #5) so the settle Timer below fires before idle auto-quit.
setInterval(function () {}, 0x7fffffff);

var fails = [];
function check(name, cond, detail) {
    if (!cond) fails.push(name + (detail ? " — " + detail : ""));
}

setTimeout(function () {
    try {
        // After Component.onCompleted the deep-link selects /system/interface
        // and the table loads at row 0.
        check("table loaded at row 0", screen.tableRow === 0, "tableRow=" + screen.tableRow);

        // ---- #1: refresh preserves the cursor (old code reset it to 0) -------
        screen.setTableRow(1);                 // select wlan0 (row 1)
        check("setTableRow -> 1", screen.tableRow === 1, "tableRow=" + screen.tableRow);
        setPatch = null;                        // refresh below is a print, not a set
        screen.refresh();                       // simulate a push / manual `r`
        check("#1 cursor preserved across refresh", screen.tableRow === 1,
              "tableRow=" + screen.tableRow + " (0 = the bug)");

        // ---- #2: set submits only dirty fields ------------------------------
        // Open the set form on the selected row (wlan0), touch ONLY `name`.
        screen.openSetForm();
        screen.setField("name", "renamed");
        setPatch = null;                        // ignore openSetForm's own print
        screen.submitForm();

        check("#2 set exec captured", setPatch !== null, "no set exec seen");
        if (setPatch) {
            var keys = Object.keys(setPatch).sort();
            check("#2 only dirty field sent",
                  keys.length === 1 && keys[0] === "name",
                  "sent=[" + keys.join(",") + "] (whole row = the bug)");
            check("#2 dirty value correct", setPatch.name === "renamed",
                  "name=" + setPatch.name);
        }
    } catch (e) {
        fails.push("threw: " + (e && e.message ? e.message : String(e)));
    }

    if (fails.length) {
        console.error("FAIL:\n  " + fails.join("\n  "));
        exit(1);
    } else {
        console.log("OK: cli-view regressions (#1 cursor preserve, #2 dirty-only set)");
        exit(0);
    }
}, 120);
