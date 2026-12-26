#!/usr/bin/env qorejs
// Layout properties that change, are taken back, or meet each other (review findings R10-8,
// R10-13 to R10-16, R10-19).
var t = require("./tui-cases.js"), check = t.check, screen = t.screen, rect = t.rect;

t.run([
// ---- Tui.*
function () {
    screen("property bool on: true; property alias h: h; Hbox { id: h; " +
           "Label { text: 'aaa'; Tui.fillWidth: s.on } Label { text: 'bbb'; Tui.preferredWidth: s.on ? 10 : 0 } " +
           "Label { text: 'ccc'; Tui.leftMargin: s.on ? 4 : 0 } Label { text: 'ddd'; Tui.flexGrow: s.on ? 1 : -1 } " +
           "Label { text: 'e'; Tui.minimumWidth: s.on ? 6 : 0 } Label { text: 'fffff'; Tui.maximumWidth: s.on ? 2 : 0 } }");
}, function (s) {
    check("applied", [1, 4, 5].map(i => s.h.children[i].width), [10, 6, 2]);
    s.on = false;
}, function (s) {
    check("and taken back", [0, 1, 2, 3, 4, 5].map(i => rect(s.h.children[i])),
          ["0 0 3 1", "3 0 3 1", "6 0 3 1", "9 0 3 1", "12 0 1 1", "13 0 5 1"]);
    screen("property alias a: a; property alias b: b; property alias c: c; property alias i: i; property bool on: false; " +
           "Vbox { Tui.fillWidth: true; alignItems: Tui.AlignCenter; Label { id: a; text: 'x'; Tui.fillWidth: true } " +
           "Label { id: b; text: 'xx'; Tui.margins: 2; Tui.leftMargin: 0 } " +
           "Item { id: c; width: 10; height: 1; Tui.fillWidth: s.on } Hbox { Tui.preferredWidth: 1; Input { id: i } } }");
}, function (s) {
    check("filling across a centered container", rect(s.a), "0 0 80 1");
    check("margins without the left one", [s.b.x, s.b.y], [38, 3]);
    check("a width without filling", s.c.width, 10);
    check("the least width of an Input", s.i.width, 3);
    s.on = true;
}, function (s) {
    check("filling with a width", s.c.width, 80);
    s.on = false;
}, function (s) {
    check("not any more", s.c.width, 10);
    screen("property alias a: a; Hbox { flexDirection: Tui.RowReverse; Tui.fillWidth: true; Label { text: 'b' } " +
           "Label { id: a; text: 'a'; Tui.fillWidth: true } }");
}, function (s) {
    check("a row from the right is a row", rect(s.a), "0 0 79 1");

// ---- containers
    screen("Grid { columns: 3; spacing: 1; Tui.fillWidth: true; Repeater { model: 6; delegate: Label { text: 'c' + index } } }");
}, function (s) {
    check("a Grid with spacing", t.rows().map(r => r.split(/ +/).length), [3, 1, 3]);
    s.ttyResize(31, 10);
}, function (s) {
    check("in a small window", t.rows(), ["c0        c1         c2", "", "c3        c4         c5"]);
    screen("property alias g: g; Hbox { width: 40; padding: 1; Grid { id: g; border: true; padding: 2; columns: 4; spacing: 2; " +
           "Tui.fillWidth: true; Repeater { model: 4; delegate: Label { text: 'c' + index } } } }");
}, function (s) {
    check("one with everything", [s.g.width, s.g.height], [38, 7]);
    screen("Hbox { flexWrap: Tui.Wrap; Tui.preferredWidth: 6; Label { text: 'aaa' } Label { text: 'bbb' } Label { text: 'ccc' } }");
}, function () {
    check("an Hbox that wraps", t.rows(), ["aaabbb", "ccc"]);
    screen("property alias v: v; Vbox { id: v; width: 12; border: true; padding: 1; Label { text: 'in' } }");
}, function (s) {
    check("border and padding", [t.rows()[2].replace(/[^ a-z]/g, "|"), s.v.height], ["| in       |", 5]);
    s.v.border = false;
}, function (s) {
    check("without the border", t.rows(), ["", " in"]);
    s.v.border = true;
    s.v.padding = 0;
}, function (s) {
    check("without the padding", t.rows()[1].replace(/[^ a-z]/g, "|"), "|in        |");

// ---- the Screen itself
    screen("property alias h: h; theme: h; Theme { id: h; base: ({ fg: 0xff0000 }) } Label { text: 'x' }");
}, function (s) {
    s.ttyCapturedOutput();
    s.padding = 2;
}, function (s) {
    check("padding of the Screen", t.rows(), ["", "", "  x"]);
    t.before = s.ttyCapturedOutput().length;
    s.h.base = { fg: 0x00ff00 };
}, function (s) {
    check("its theme", s.ttyCapturedOutput().length > t.before, true);

// ---- Stack
    screen("property alias k: k; property alias r: r; property alias p: p; property int n: 3; property int counts: 0; " +
           "Stack { id: k; currentIndex: 1; onCountChanged: s.counts++; Repeater { id: r; model: s.n; delegate: Label { text: 'p' + index } } " +
           "Popup { id: p; Button { text: 'pop'; focus: true } } }");
}, function (s) {
    check("starts with its page", [t.rows(), s.k.count, s.k.currentIndex, s.p.visible], [["p1"], 3, 1, false]);
    s.k.currentIndex = 2;
}, function (s) {
    check("another", t.rows(), ["p2"]);
    s.n = 5;
}, function (s) {
    check("more pages", [t.rows(), s.k.count, s.k.currentIndex], [["p2"], 5, 2]);
    s.n = 2;
}, function (s) {
    check("fewer pages", [t.rows(), s.k.count, s.k.currentIndex], [["p1"], 2, 1]);
    check("countChanged", s.counts > 2, true);
    s.k.currentIndex = -3;
    check("below 0", s.k.currentIndex, 0);

    screen("property alias k: k; Q.Stack { id: k; currentIndex: 1; Repeater { model: 3; delegate: Label { text: 'q' + index } } " +
           "Popup { Label { text: 'pop' } } }", "import TuiQml as Q\nScreen");
}, function (s) {
    check("the QML one", [t.rows(), s.k.count], [["q1"], 3]);

// ---- geometry signals
    screen("property alias l: l; property alias b: b; property string trace; Vbox { id: box; Tui.fillWidth: true; " +
           "Label { id: l; text: 'w=' + box.width; onWidthChanged: s.trace += width + ' ' } } " +
           "Label { id: b; x: 5; y: 3; text: 'at ' + x + ',' + y }");
}, function (s) {
    check("width in a binding", t.rows(), ["w=80", "", "", "     at 5,3"]);
    s.ttyResize(100, 10);
}, function (s) {
    check("in the frame of the change", t.rows()[0], "w=100");
    check("signalled", s.trace, "80 100 ");
    screen("property alias b: b; Item { x: 10; y: 2; width: 20; height: 3; Label { id: b; x: 5; text: 'b' } }");
}, function (s) {
    check("relative to the parent", s.b.x, 15);
    s.b.x = 15;         // where it is on the screen now
}, function (s) {
    check("a value that is the place on the screen", s.b.x, 25);
    // Never settles: does it end?
    screen("Hbox { id: box; Label { text: box.width > 9 ? 'short' : 'a long text' } }");
}, function () {}, function () {
    check("a size that depends on itself", t.rows().length, 1);
}]);
