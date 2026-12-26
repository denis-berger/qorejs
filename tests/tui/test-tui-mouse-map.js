#!/usr/bin/env qorejs
// Which item gets a click or the wheel, in a ScrollView and around Popups (review findings
// R10-6, R10-7, R10-10, R10-11).
var t = require("./tui-cases.js"), check = t.check, screen = t.screen, click = t.click;

t.run([
function () {
    screen("property string hit; property string at; mouseMode: Screen.Implicit; property alias v: v; " +
           "Vbox { Label { text: 'title' } ScrollView { id: v; width: 20; height: 4; Vbox { " +
           "Repeater { model: 10; delegate: Button { text: 'b' + index; focus: true; onClicked: s.hit += index + ' '; " +
           "onReleased: (ev) => s.at = ev.x + ',' + ev.y } } } } }");
}, function () {
    click(2, 1);
}, function (s) {
    check("the first row", [s.hit, s.at], ["0 ", "2,0"]);
    s.v.scrollY = 5;
}, function () {
    click(2, 3);
}, function (s) {
    check("scrolled", [s.hit, s.at], ["0 7 ", "2,7"]);
    // The row above the view is scrolled out of it: a click there is one on the title.
    click(2, 0);
}, function (s) {
    check("beside the view", s.hit, "0 7 ");
    screen("property string hit; mouseMode: Screen.Implicit; Vbox { Label { text: 'title' } " +
           "ScrollView { width: 40; height: 8; border: true; Vbox { Label { text: 'inner' } " +
           "ScrollView { width: 20; height: 3; Vbox { Repeater { model: 5; delegate: Button { text: 'n' + index; " +
           "onClicked: s.hit += index } } } } } } }");
}, function () {
    click(3, 4);
    click(3, 1);        // the border
}, function (s) {
    check("a view in a view with a border", s.hit, "1");
    screen("mouseMode: Screen.Implicit; property alias i: i; Hbox { Label { text: '12345' } " +
           "ScrollView { width: 30; height: 5; Vbox { Input { id: i; focus: true; text: 'abcdefgh'; width: 20 } } } }");
}, function () {
    click(7, 0);
}, function (s) {
    check("the cursor of an Input", s.i.cursorPosition, 2);

// ---- the wheel
    screen("mouseMode: Screen.Implicit; property alias v: v; property int own: 0; ScrollView { id: v; width: 20; height: 4; Vbox { " +
           "Item { contentWidth: 5; contentHeight: 1; onWheel: s.own++ } " +
           "Repeater { model: 20; delegate: Button { text: 'r' + index } } } }");
}, function () {
    t.wheelDown(2, 0);
}, function (s) {
    check("an item that uses it", [s.own, s.v.scrollY], [1, 0]);
    t.wheelDown(2, 2);
}, function (s) {
    check("one that does not", [s.own, s.v.scrollY > 0], [1, true]);

// ---- Popups
    screen("mouseMode: Screen.Implicit; property int pop: 0; property int behind: 0; property alias n: n; property alias d: d; " +
           "Item { id: under; Tui.fillWidth: true; Tui.fillHeight: true; onPressed: s.behind++ } " +
           "Popup { id: d; closeOnClickOutside: true; Button { text: 'dialog'; onClicked: s.pop += 100 } } " +
           "Popup { id: n; modal: false; Button { text: 'undo'; onClicked: s.pop++ } }");
}, function (s) {
    s.n.open = true;
}, function (s) {
    click(s.n.x + 2, s.n.y);
}, function (s) {
    check("a button in a non-modal one", [s.pop, s.behind], [1, 0]);
    click(0, 0);
}, function (s) {
    check("what is beside it", [s.pop, s.behind, s.n.open], [1, 1, true]);
    s.n.closeOnClickOutside = true;
    click(s.n.x + 2, s.n.y);
}, function (s) {
    check("in one that goes with a click outside", [s.pop, s.behind, s.n.open], [2, 1, true]);
    click(0, 0);
}, function (s) {
    // The click counts for what was hit as well (R15-8).
    check("beside that", [s.pop, s.behind, s.n.open], [2, 2, false]);
    s.pop = s.behind = 1;
    s.n.closeOnClickOutside = false;
    s.n.open = false;
    s.d.open = true;
    s.n.open = true;
}, function (s) {
    click(0, 0);
}, function (s) {
    check("behind a modal one, below a note", [s.behind, s.d.open], [1, false]);
    screen("mouseMode: Screen.Implicit; property int behind: 0; property alias p: p; " +
           "Vbox { onPressed: s.behind++; Popup { id: p; width: 20; height: 5; onPressed: (ev) => ev.accepted = false; " +
           "Label { text: 'x' } } }");
}, function (s) {
    s.p.open = true;
}, function (s) {
    click(s.p.x + 10, s.p.y + 4);
}, function (s) {
    check("what a modal one leaves goes to nobody", s.behind, 0);
    screen("mouseMode: Screen.Implicit; property alias p: p; property string hit; Popup { id: p; border: true; " +
           "ScrollView { width: 20; height: 3; Vbox { Repeater { model: 5; delegate: Button { text: 'r' + index; " +
           "onClicked: s.hit += index } } } } }");
}, function (s) {
    s.p.open = true;
}, function (s) {
    var row = t.rows().findIndex(r => r.indexOf("[ r1 ]") >= 0);
    check("a view in a Popup is drawn", row, s.p.y + 2);
    click(t.rows()[row].indexOf("r1"), row);
}, function (s) {
    check("and clicked", s.hit, "1");

// ---- a click gives the focus
    screen("mouseMode: Screen.Implicit; property alias a: a; property alias b: b; property alias d: d; property alias x: x; " +
           "Vbox { height: 3; Input { id: a; focus: true; width: 10 } Input { id: b; focus: true; width: 10 } } " +
           "Button { id: x; text: 'x'; focus: true; onClicked: d.open = true } " +
           "Popup { id: d; Button { text: 'ok'; focus: true } }");
}, function () {
    click(3, 1);
}, function (s) {
    check("to the item", s.b.activeFocus, true);
    click(30, 2);
}, function (s) {
    check("beside the items it stays", s.b.activeFocus, true);
    click(2, 3);
}, function (s) {
    check("a click that opens a dialog", [s.d.open, s.x.activeFocus], [true, false]);
    s.d.open = false;
    check("which comes back to the button", s.x.activeFocus, true);
}]);
