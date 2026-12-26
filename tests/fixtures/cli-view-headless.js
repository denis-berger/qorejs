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
//   #3 a `set` targets the row the user SEES, by id (plans/done/024-cli-wui.md §4.1).
//      Old code indexed a fresh print by tbl.currentIndex, so a row vanishing
//      above the cursor between draw and edit pre-filled AND wrote the
//      neighbour below it.
//   #4 `set` on an id-less row (a live backend whose rows lack the key field)
//      is refused at form-open with a hint naming the id problem — old code
//      opened the form, submitted ids: [], and died on a generic
//      "no items match selector" after the user typed the edit.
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
        }),
        // Degenerate live backend: rows lack the key field, so they carry no
        // id and cannot be targeted by set at all (#4).
        raw: cli.resource({
            backend: cli.live(function () {
                return [{ label: "a" }, { label: "b" }];
            }, { update: function (id, patch) { return patch; } }),
            schema: { label: "string" }
        })
    }
});

// Spy on the core's set verb BEFORE the Screen copies it (see header note).
var origExec = tree.exec;
var setPatch = null;
var setOpts = null;
tree.exec = function (path, verb, opts) {
    if (verb === "set") {
        setPatch = Object.assign({}, (opts && opts.params) || {});
        setOpts = opts;
    }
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

        // ---- #3: set targets the row by id, not by index --------------------
        // Resync the table, put the cursor on row 1 (wlan0 — now "renamed"),
        // then delete eth0 straight in the backend WITHOUT a refresh: the table
        // still draws [eth0, renamed, lo], the backend holds [renamed, lo].
        screen.refresh();
        screen.setTableRow(1);
        var before = ifaces.list();
        var wlanId = before[1].id, loId = before[2].id;
        ifaces.remove(before[0].id);
        screen.openSetForm();
        check("#3 form pre-filled from the seen row",
              screen.formValues.name === "renamed",
              "name=" + screen.formValues.name + " (lo = the bug)");
        screen.setField("mtu", "9000");
        setOpts = null;
        screen.submitForm();
        check("#3 set sent ids, not a selector",
              setOpts && setOpts.ids && setOpts.ids.length === 1 && !setOpts.selector,
              "opts=" + JSON.stringify(setOpts));
        var after = ifaces.list();
        var byId = {};
        for (var i = 0; i < after.length; i++) byId[String(after[i].id)] = after[i];
        check("#3 seen row written", byId[String(wlanId)] && byId[String(wlanId)].mtu === 9000,
              "wlan mtu=" + (byId[String(wlanId)] || {}).mtu);
        check("#3 neighbour untouched", byId[String(loId)] && byId[String(loId)].mtu === 65536,
              "lo mtu=" + (byId[String(loId)] || {}).mtu + " (9000 = the bug)");

        // ---- #4: set on an id-less row is refused at OPEN, with a hint ----
        screen.selectNode("/system/raw");
        screen.submitCb = null;               // #3 left one behind; refusal must not
        screen.openSetForm();
        check("#4 form not opened", screen.submitCb === null,
              "submitCb set = the bug (submit would die on 'no items match selector')");
        check("#4 hint names the id problem", /no id/.test(screen.hint),
              "hint=" + screen.hint);
    } catch (e) {
        fails.push("threw: " + (e && e.message ? e.message : String(e)));
    }

    if (fails.length) {
        console.error("FAIL:\n  " + fails.join("\n  "));
        exit(1);
    } else {
        console.log("OK: cli-view regressions (#1 cursor preserve, #2 dirty-only set, #3 id-targeted set, #4 id-less set refused)");
        exit(0);
    }
}, 120);
