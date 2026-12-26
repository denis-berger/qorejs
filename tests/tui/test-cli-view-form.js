#!/usr/bin/env qorejs
// The forms and the start of cli.runView() (lib/cli-view.qml), review findings R13-7, R13-11,
// R13-13 and R13-17.
var t = require("./tui-cases.js"), check = t.check, cli = require("../../lib/cli");
var rows = cli.array([{ name: "r1", kind: "odd", n: null }]), many = {};
for (var i = 0; i < 14; i++) many["f" + i] = "string";
var tree = cli.tree({
    a: cli.resource({
        schema: { name: { type: "string", required: true }, kind: { type: "enum", values: ["x", "y", "z", "u", "v", "w"], required: true }, n: "int" },
        backend: rows
    }),
    live: cli.resource({ schema: { name: "string" }, backend: cli.live(function () { return [{ name: "l" }]; }) }),
    z: cli.resource({ schema: many })
});
var s = null;
function view(path, height) {
    if (s) s.destroy();
    s = Qt.createComponent("file://" + __dirname + "/../../lib/cli-view.qml").createObject(null, { core: tree, startPath: path });
    s.ttyResize(80, height || 24);
}
function screen() { return s.inspect().split("\n"); }
// The rows of the form between its frame, without it.
function form() {
    return screen().map(function (r) { return (r.match(/│(.*)│/) || [])[1]; })
                   .filter(function (r) { return r !== undefined && r.trim() !== ""; })
                   .map(function (r) { return r.replace(/[█▀▄ ]+$/, "").trim(); });
}
function key(text) { s.ttySendInput(text); }

t.run([
    function () { view("/"); },
    function () {},
    function () {
        check("at the root", [s.currentPath, s.hint], ["/", "container — 3 children (select one in the tree)"]);
        key("e");
    },
    function () { check("nothing to edit", [s.hint, form()], ["nothing to edit here", []]); view("/nope"); },
    function () {},
    function () { check("no such path", [s.currentPath, s.hint], ["/", "no such path: /nope"]); view("/live"); },
    function () {},
    function () { key("a"); },
    function () { check("caps", [s.hint, form()], ["rows cannot be added here", []]); view("/a"); },
    function () {},
    function () { key("a"); },
    function () {},
    function () {
        check("a new row", form(), ["name *", "kind *          > (none)", "x", "y", "z", "u", "n", "[ OK ]  [ Cancel ]"]);
        s.submitForm();
    },
    function () {},
    function () {
        check("nothing is taken for chosen", s.formErrors, { name: "field 'name' is required", kind: "field 'kind' is required" });
        key("new\t\x1b[B");            // down to x
    },
    function () { s.submitForm(); },
    function () {
        check("the first value", rows.list()[1], { name: "new", kind: "x", id: 2 });
        s.setTableRow(0);
        key("e");
    },
    function () {},
    function () {
        check("a value that is none of the list, and none at all", form().slice(1, 2).concat(form().slice(6, 7)), ["kind *          > odd", "n"]);
        key("\x1b[F!\t\t5\x7f");       // the name; a number, taken back
    },
    function () {
        check("changed", Object.keys(s.formDirty).filter(function (k) { return s.formDirty[k]; }), ["name"]);
        s.submitForm();
    },
    function () { check("written", rows.list()[0], { name: "r1!", kind: "odd", n: null, id: 1 }); view("/z", 24); },
    function () {},
    function () { key("a"); },
    function () {},
    function () {
        check("the buttons of a long form", form().pop(), "[ OK ]  [ Cancel ]");
        check("its first field", form()[0], "f0");
        key(new Array(14).join("\t") + "last");
    },
    function () {},
    function () {
        check("Tab goes down to the last field", form().slice(-2), ["f13             last", "[ OK ]  [ Cancel ]"]);
        s.submitForm();
    },
    function () { check("its text", tree.exec("/z", "print").items[0].f13, "last"); }
]);
