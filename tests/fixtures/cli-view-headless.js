#!/usr/bin/env qorejs
// lib/cli-view.qml, called by its functions and read by its properties, without a terminal
// (QOREJS_TTY=buffer, from test-cli-view-headless.sh):
//
//   #1 a refresh keeps the cursor of the table
//   #2 `set` sends only the fields that were changed, so it does not undo what somebody else
//      wrote meanwhile
//   #3 `set` changes the row on the screen, by its id, even if one above it is gone by now
//   #4 `set` on a row without an id is refused before the form opens
//
// createObject() copies `core`, so what listens to exec() is put in before.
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
        // Rows without an id (#4).
        raw: cli.resource({
            backend: cli.live(function () {
                return [{ label: "a" }, { label: "b" }];
            }, { update: function (id, patch) { return patch; } }),
            schema: { label: "string" }
        })
    }
});

// Before the Screen copies it.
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

// Keeps the process alive.
setInterval(function () {}, 0x7fffffff);

var fails = [];
function check(name, cond, detail) {
    if (!cond) fails.push(name + (detail ? " — " + detail : ""));
}

setTimeout(function () {
    try {
        check("table loaded at row 0", screen.tableRow === 0, "tableRow=" + screen.tableRow);

        // ---- #1: refresh preserves the cursor (old code reset it to 0) -------
        screen.setTableRow(1);                 // select wlan0 (row 1)
        check("setTableRow -> 1", screen.tableRow === 1, "tableRow=" + screen.tableRow);
        setPatch = null;                        // refresh below is a print, not a set
        screen.refresh();                       // simulate a push / manual `r`
        check("#1 cursor preserved across refresh", screen.tableRow === 1,
              "tableRow=" + screen.tableRow + " (0 = the bug)");

        // ---- #2: set submits only dirty fields ------------------------------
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
        // Row 1 is wlan0, "renamed" now. eth0 goes away, and the table is not told.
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
