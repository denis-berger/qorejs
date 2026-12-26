#!/usr/bin/env qorejs
// Items that come, move and go at run time (review findings R10-1 to R10-4, R10-23): each
// case ended the process, or left a pointer to freed memory for the next frame.
Sys.setenv("QOREJS_TTY", "buffer");

var failed = 0, s = null, x = null;
function check(what, got, want) {
    got = JSON.stringify(got), want = JSON.stringify(want);
    if (got === want) return;
    failed++;
    console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want);
}
function screen(body) {
    if (s) s.destroy();
    s = Qt.createQmlObject("import QtQml\nimport Tui\nScreen { id: s; " + body + " }", Qt.application, "case");
}
function rows() { return s.inspect().replace(/\n+$/, "").split("\n").map(r => r.replace(/ +$/, "")); }
function keys(text) { s.ttySendInput(text); }

var LABEL = "property Component c: Component { Label { text: 'new' } } ";

var steps = [
// ---- a Repeater whose model a delegate changes
function () {
    screen("property int n: 3; property string trace; Vbox { Repeater { model: s.n; delegate: " +
           "Button { id: b; text: 'b' + index; focus: true; " +
           "onClicked: { s.n -= 1; s.trace += index + b.text + ' ' } } } }");
}, function () {
    keys("\r");
}, function () {
    check("a delegate's key handler shrinks the model", [s.n, s.trace, rows()], [2, "0b0 ", ["[ b0 ]", "[ b1 ]"]]);
    screen("mouseMode: Screen.Implicit; property int n: 2; Vbox { Repeater { model: s.n; delegate: " +
           "Button { text: 'b' + index; onClicked: s.n = 1 } } }");
}, function () {
    keys("\x1b[<0;2;2M");
}, function () {
    keys("\x1b[<0;2;2m");
    check("its mouse handler does", [s.n, rows()], [1, ["[ b0 ]"]]);
    screen("property int n: 3; property string trace; Vbox { Repeater { model: s.n; delegate: " +
           "Label { text: 'b' + index; Timer { interval: 1; running: index === 2; onTriggered: s.n = 1 } " +
           "Component.onDestruction: s.trace += index } } }");
}, function () {}, function () {
    check("a timer in a delegate does", [s.n, rows(), s.trace], [1, ["b0"], "012"]);
    screen("property int n: 3; Vbox { Repeater { model: s.n; delegate: Label { text: 'b' + index; " +
           "Component.onCompleted: if (s.n === 3) s.n = 2 } } }");
}, function () {}, function () {
    check("a delegate does while it is created", rows(), ["b0", "b1"]);
    // The data is gone before the delegates are: their bindings must not run then,
    // also not those of the row whose handler removes it.
    screen("property var list: ['a', 'b', 'c']; Vbox { Repeater { model: s.list.length; delegate: " +
           "Button { text: s.list[index].toUpperCase(); focus: true; Tui.leftMargin: s.list[index].length; " +
           "onClicked: s.list = s.list.filter((e, i) => i !== index) } } }");
}, function () {
    keys("\t\t");
}, function () {
    keys("\r");
}, function () {
    check("the last row removes itself", rows(), [" [ A ]", " [ B ]"]);
    s.list = ["z"];
}, function () {
    check("the list shrinks", rows(), [" [ Z ]"]);
    screen("property alias v: v; " + LABEL + "Vbox { id: v; Label { id: top; text: 'top' } " +
           "Repeater { id: r; model: 1; delegate: Label { text: 'r' + index } } Label { text: 'end' } } " +
           "property alias r: r; property alias top: top; property Component box: Component { Vbox {} }");
}, function () {
    x = s.box.createObject(null);
    s.adopt(x);
    x.adopt(s.top);
    s.r.model = 2;
}, function () {
    check("an item before a Repeater moves away", rows(), ["r0", "r1", "end", "top"]);
    screen("property alias v: v; property Component c: Component { Repeater { model: 2; delegate: " +
           "Label { text: 'r' + index } } } Vbox { id: v; Label { text: 'one' } }");
}, function () {
    x = s.c.createObject(s.v);
    s.v.adopt(x);
}, function () {
    check("a Repeater made at run time", rows(), ["one", "r0", "r1"]);
    x.destroy();
}, function () {}, function () {
    check("takes its delegates with it", rows(), ["one"]);

// ---- a child for an item that measures itself
    screen("Item { contentWidth: 9; contentHeight: 1; Label { text: 'in' } } Label { text: 'after' }");
}, function () {
    check("an Item with a content size and a child", rows(), ["in", "after"]);
    screen(LABEL + "property alias i: i; Item { id: i; contentWidth: 9; contentHeight: 2 } Label { text: 'after' }");
}, function () {
    check("without one", rows(), ["", "", "after"]);
    x = s.c.createObject(null);
    s.i.adopt(x);
}, function () {
    check("gets one", rows(), ["new", "after"]);
    x.destroy();
}, function () {}, function () {
    check("and loses it", rows(), ["", "", "after"]);
    screen(LABEL + "property alias b: b; property alias l: l; Button { id: b; text: 'go' } Label { id: l; text: 'label' }");
}, function () {
    s.b.adopt(s.c.createObject(null));
    s.l.children.push(s.c.createObject(null));
}, function () {
    check("widgets get one", rows(), ["[ go ]new", "labelnew"]);
    screen(LABEL + "property alias t: t; Terminal { id: t } List { model: ['a'] }");
}, function () {
    s.t.adopt(s.c.createObject(null));
    for (var i = 0; i < s.children.length; i++) s.children[i].adopt(s.c.createObject(null));

// ---- an item that moves
    screen(LABEL + "property alias a: a; property alias b: b; Vbox { id: a; Label { text: 'A' } } Vbox { id: b; Label { text: 'B' } }");
}, function () {
    x = s.c.createObject(null);
    s.a.adopt(x);
    s.b.adopt(x);
    check("is in one place", [s.a.children.length, s.b.children.length], [1, 2]);
}, function () {
    check("and drawn there", rows(), ["A", "B", "new"]);
    x.destroy();
}, function () {}, function () {
    check("destroy() takes it off the screen", rows(), ["A", "B"]);
    s.b.adopt(s.a);
    s.a.adopt(s.b);
}, function () {
    check("no item goes into itself", rows(), ["B", "A"]);

// ---- a Theme, a Skin and a Component that only C++ refers to
    screen("property Component t: Component { Theme { base: ({ fg: 0x123456 }) } } property Component k: Component { Skin { " +
           "components: ({ Label: a }); property Component a: Component { Item { contentHeight: 1; contentWidth: 4; " +
           "onPaintRequested: (p) => p.text(0, 0, 'skin') } } } } property Component c: Component { Label {} } property alias v: v; Vbox { id: v }");
    s.theme = s.t.createObject(null);
    s.skin = s.k.createObject(null);
}, function () {
    gc();
}, function () {
    gc();
    s.v.adopt(s.c.createObject(s.v));
}, function () {
    check("stay while they are in use", [s.resolveRole("base").fg, rows()], [0x123456, ["skin"]]);
    s.theme.destroy();
    s.skin.destroy();
}, function () {}, function () {
    check("destroy() ends them", [s.theme, s.skin, s.resolveRole("base").fg], [null, null, -1]);
    s.v.adopt(s.c.createObject(null));
}, function () {
    // Components of a file: no document declares them.
    screen("property alias r: r; property alias v: v; property alias k: k; skin: Skin { id: k } " +
           "Vbox { id: v; Repeater { id: r; model: 2 } } property Component c: Component { Button { text: 'go' } }");
}, function () {
    s.r.delegate = Qt.createComponent("file://" + __dirname + "/fixtures/tree-delegate.qml");
    s.k.components = { Button: Qt.createComponent("file://" + __dirname + "/fixtures/tree-skin.qml") };
}, function () {
    gc();
    s.v.adopt(s.c.createObject(s.v));
}, function () {
    check("a delegate and a skin from files", rows(), ["row 0", "row 1", "<go>"]);
    if (failed) { console.error(failed + " failed"); exit(1); return; }
    console.log("OK");
    exit(0);
}];

(function next() {
    var step = steps.shift();
    try { step(); } catch (e) { console.error("FAIL: " + e + "\n" + e.stack); exit(1); return; }
    if (steps.length) setTimeout(next, 15);
})();
