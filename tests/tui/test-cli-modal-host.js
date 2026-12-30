#!/usr/bin/env qorejs
// The line front-end of a CLI (lib/cli-tui.qml): modals that are done at once or that somebody
// else destroys (lib/modal-host.js, review finding R13-8). Ctrl-C with text on the line:
// test-cli-ctrlc.sh.
var t = require("./tui-cases.js"), check = t.check, cli = require("../../lib/cli");
var dir = "/tmp/qorejs-modal-" + Sys.pid;
new QDir().mkpath(dir);
function file(name, text) {
    var f = new QFile(dir + "/" + name);
    f.open(QIODevice.WriteOnly); f.write("import QtQml\nimport Tui\n" + text); f.close();
}
file("once.qml", "Vbox { signal done(var result); property var give; " +
     "Component.onCompleted: { done(give); done('again') } Label { text: 'modal' } }");
file("gone.qml", "Vbox { id: v; signal done(var result); Component.onCompleted: Qt.callLater(function () { v.destroy() }) }");
file("none.qml", "Vbox { }");
file("need.qml", "Vbox { signal done(var result); required property int need }");
file("stay.qml", "Vbox { signal done(var result); Input { focus: true } }");

var quit = false, got = [], core = cli.tree(cli.container({
    verbs: [cli.verb("late", function () { return new Promise(function (ok) { setTimeout(function () { ok("said later"); }, 1); }); })],
    children: { a: cli.resource({ schema: { name: "string" } }) } }));
var r = cli.runTui(core);
function open(name, props) {
    core.openModal("file://" + dir + "/" + name, props || {}).then(function (v) { got.push(v); }, function (e) {
        // With Qt 6.12 the place in a QML error is "url:3:3: ", before it was "url:3 ".
        got.push(String(e.message).split(": ").pop().replace(/^file:\S*:\d+ /, "")); });
}
function step(name, props, want) {
    return [function () { got = []; open(name, props); }, function () {}, function () {},
            function () { check(name, [got, r.fullscreen], [want, false]); }];
}
function key(text) { r.ttySendInput(text); }

t.run([].concat(
    [
        function () { key("late\r"); }, function () {}, function () {},
        function () { check("a verb that is done later", /said later/.test(r.ttyCapturedOutput() + ""), true); }
    ],
    step("once.qml", { give: 5 }, [5]),
    step("gone.qml", {}, ["the modal was destroyed"]),
    step("none.qml", {}, ["file://" + dir + "/none.qml must declare `signal done(var result)`"]),
    step("need.qml", {}, ["Required property need was not initialized"]),
    [
        function () { got = []; open("stay.qml"); },
        function () {},
        function () { check("a modal that stays", r.fullscreen, true); key("\x03"); },
        function () {},
        function () {
            check("Ctrl-C ends it", [got, r.fullscreen], [["interrupted"], false]);
            new QDir(dir).removeRecursively();
        }
    ]
));
