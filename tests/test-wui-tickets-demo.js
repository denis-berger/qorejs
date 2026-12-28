#!/usr/bin/env qorejs
// requires: sql
// The demo page has a tickets.qml of its own, with an array where the example has SQLite
// (site/tickets.qml, examples/wui/tickets/tickets.qml). Both get the same calls here and have
// to say the same: the page shows the other files of the example with it.
var t = require("../lib/test");
var proxy = require("../lib/device-proxy");

function open(path) {
    var comp = Qt.createComponent("file://" + __dirname + "/../" + path);
    if (comp.status === 3) throw new Error(comp.errorString());
    var doc = comp.createObject(null), said = [];
    doc.changed.connect(function (id) { said.push(id); });
    return { doc: doc, said: said };
}
Sys.unsetenv("TICKETS_DB");                 // in memory, with the tickets to look at
var sql = open("examples/wui/tickets/tickets.qml"), demo = open("site/tickets.qml");

function interfaceOf(side) {
    var iface = proxy.localInterface(repl.interfaceOf(side.doc), side.doc);
    delete iface.typeName;                  // the engine's: "QObject_QML_4"
    return iface;
}

// What a tab would get: the answer as JSON, without the times, or the message.
function answer(side, call) {
    var value;
    try { value = side.doc[call[0]].apply(side.doc, call.slice(1)); } catch (e) { return "refused: " + e.message; }
    return JSON.stringify(value, function (key, v) {
        if (key === "created") return v > 0;
        return v && typeof v === "object" && !Array.isArray(v)      // in the order of names
            ? Object.keys(v).sort().reduce(function (o, k) { o[k] = v[k]; return o; }, {}) : v;
    });
}
function same(calls) {
    calls.forEach(function (call) {
        var name = call[0] + "(" + JSON.stringify(call.slice(1)).slice(1, -1).slice(0, 60) + ")";
        t.equal(answer(demo, call), answer(sql, call), name);
        t.deepEqual(demo.said, sql.said, name + ": changed()");
        t.equal(demo.doc.openCount, sql.doc.openCount, name + ": openCount");
    });
}
function refused(call, why) {
    same([call]);
    t.equal(answer(demo, call), "refused: " + why, call[0]);
}

t.run("the same interface", function () {
    t.deepEqual(interfaceOf(demo), interfaceOf(sql));
});
t.run("the same tickets to look at", function () {
    same([["find", "", "all"], ["get", 1], ["get", 2], ["get", 3]]);
    t.equal(demo.doc.find("", "all").length, 3);
    t.equal(demo.doc.openCount, 2);
});
t.run("search and filter", function () {
    same([["find", "", "open"], ["find", "", "closed"], ["find", "THE", "all"], ["find", "door", "closed"], ["find", "%", "all"]]);
    t.equal(demo.doc.find("THE", "all").length, 2);
});
t.run("writing", function () {
    same([["create", "ben", "  The <b>bell</b> ", " rings\ntwice "], ["get", 4],
          ["edit", "ben", 4, 1, "The bell", ""], ["get", 4],
          ["comment", "ada", 4, " yes "], ["comment", "ben", 1, "Done."], ["get", 1], ["get", 4],
          ["setOpen", "ada", 4, false], ["setOpen", "ada", 4, false], ["setOpen", "ada", 3, true], ["find", "", "all"]]);
    t.equal(demo.said.length, 7);
    t.equal(demo.doc.get(4).version, 2);
});
t.run("what is refused", function () {
    refused(["edit", "ada", 4, 2, "Mine", ""], "Only ben can change this ticket.");
    refused(["edit", "ben", 4, 1, "Late", ""], "This ticket was changed while you were writing.");
    refused(["edit", "ben", 4, 2, " ", ""], "A ticket needs a title.");
    refused(["create", "ada", "x".repeat(201), ""], "The title is too long.");
    refused(["create", "ada", "x", "y".repeat(20001)], "The text is too long.");
    refused(["create", "", "x", ""], "Log in first.");
    refused(["setOpen", "", 1, false], "Log in first.");
    refused(["comment", "", 1, "x"], "Log in first.");
    refused(["comment", "ada", 1, "  "], "There is nothing in this comment.");
    refused(["comment", "ada", 99, "x"], "There is no ticket 99.");
    refused(["setOpen", "ada", 0, true], "There is no ticket 0.");
    same([["get", 99], ["find", "", "all"], ["get", 4], ["create", "ada", "after all that", ""], ["get", 5], ["comment", "ada", 5, "one"], ["get", 5]]);
});
t.summary();
