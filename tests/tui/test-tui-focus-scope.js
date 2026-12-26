#!/usr/bin/env qorejs
// Who has the keyboard when items are hidden, destroyed or behind a Popup (review findings
// R10-9 to R10-12, R10-22).
var t = require("./tui-cases.js"), check = t.check, screen = t.screen, keys = t.keys;

var ESC_TIME = function () {};      // a lone Escape is one only after 50 ms

t.run([
// ---- hidden
function () {
    screen("property alias k: k; property string hits; Stack { id: k; " +
           "Vbox { Button { text: 'a'; focus: true; onClicked: s.hits += 'a' } } " +
           "Vbox { Label { text: 'l' } Button { text: 'b'; focus: true; onClicked: s.hits += 'b' } } } " +
           "Button { text: 'z'; focus: true; onClicked: s.hits += 'z' }");
}, function (s) {
    keys("\r");
    s.k.currentIndex = 1;
    keys("\r");         // before the next frame, too
}, function (s) {
    s.k.currentIndex = 0;
}, function (s) {
    keys("\r");
}, function (s) {
    check("the focus follows the page of a Stack", s.hits, "aba");
    screen("property alias a: a; property alias b: b; property alias p: p; property int hits: 0; " +
           "Vbox { id: p; Button { id: a; text: 'a'; focus: true; onClicked: s.hits++ } } Button { id: b; text: 'b'; focus: true }");
}, function (s) {
    s.p.visible = false;
}, function (s) {
    check("the container is hidden", [s.a.activeFocus, s.b.activeFocus], [false, true]);
    s.b.visible = false;
}, function (s) {
    keys("\r");
    check("nothing is left that can have it", [s.b.activeFocus, s.hits], [false, 0]);
    s.p.visible = true;
}, function (s) {
    check("something is there again", s.a.activeFocus, true);
    s.b.visible = true;
}, function (s) {
    s.a.focus = false;
}, function (s) {
    check("focus: false", [s.a.activeFocus, s.b.activeFocus], [false, true]);
    s.b.destroy();
    s.a.focus = true;
}, function () {}, function (s) {
    check("destroyed", s.a.activeFocus, true);
}, function () {
// ---- destroyed: the neighbour gets it
    screen("property alias v: v; Vbox { id: v; Button { text: 'a'; focus: true } Button { text: 'b'; focus: true } " +
           "Button { text: 'c'; focus: true } Button { text: 'd'; focus: true } }");
}, function (s) {
    keys("\t\t");
}, function (s) {
    s.v.children[2].destroy();
}, function () {}, function (s) {
    check("next to the destroyed one", [0, 1, 2].map(i => s.v.children[i].activeFocus), [false, false, true]);
    s.v.children[2].destroy();
}, function () {}, function (s) {
    check("the last one destroyed", [0, 1].map(i => s.v.children[i].activeFocus), [false, true]);
// ---- a Repeater with new delegates
    screen("property int n: 4; property alias v: v; Vbox { id: v; Repeater { model: s.n; delegate: Hbox { " +
           "Button { text: 'e' + index; focus: true } Button { text: 'x' + index; focus: true } } } }");
}, function () {
    keys("\t\t\t");
}, function (s) {
    s.n = 3;
}, function (s) {
    // children[0] is the Repeater.
    check("the same button in the same row", s.v.children[2].children[1].activeFocus, true);
    s.n = 1;
}, function (s) {
    check("that row is gone", s.v.children[1].children[1].activeFocus, true);
// ---- asking for it
    screen("property alias a: a; property alias b: b; property alias c: c; Button { id: a; text: 'a'; focus: true } " +
           "Button { id: b; text: 'b'; focus: true } Button { id: c; text: 'c'; visible: false }");
}, function (s) {
    s.b.focus = true;
    check("focus: true again takes nothing away", s.a.activeFocus, true);
    s.b.forceActiveFocus();
    check("forceActiveFocus()", [s.a.activeFocus, s.b.activeFocus], [false, true]);
    s.c.focus = true;
    check("not to a hidden item", [s.b.activeFocus, s.c.activeFocus], [true, false]);
    s.c.visible = true;
}, function (s) {
    check("which is shown in the next frame", s.c.activeFocus, true);

// ---- a modal Popup keeps the keyboard
    screen("property int hits: 0; property int keysBehind: 0; property alias a: a; property alias b: b; property alias p: p; " +
           "Vbox { onKeyPressed: s.keysBehind++; Button { id: a; text: 'a'; focus: true } " +
           "Button { id: b; text: 'del'; onClicked: s.hits++ } Popup { id: p; Button { text: 'pop'; focus: true } } }");
}, function (s) {
    s.p.open = true;
}, function (s) {
    s.b.focus = true;
    s.b.forceActiveFocus();
    keys("\rq");
}, function (s) {
    check("behind it", [s.b.activeFocus, s.hits, s.keysBehind], [false, 0, 0]);
    s.p.open = false;
    check("what asked meanwhile has it afterwards", s.b.activeFocus, true);
    screen("property int hits: 0; property alias p: p; Button { text: 'a'; focus: true; onClicked: s.hits++ } " +
           "Popup { id: p; Label { text: 'no button' } }");
}, function (s) {
    s.p.open = true;
    keys("\r");
}, function (s) {
    check("one with nothing to focus", s.hits, 0);
    s.p.open = false;
    keys("\r");
}, function (s) {
    check("and closed", s.hits, 1);

// ---- a note above the input does not
    screen("property alias i: i; property alias n: n; property alias u: u; Input { id: i; focus: true; width: 20 } " +
           "Popup { id: n; modal: false; closeOnEscape: false; Label { text: 'Saved' } } " +
           "Popup { id: u; modal: false; Button { text: 'undo'; focus: true } }");
}, function (s) {
    keys("ab");
    s.n.open = true;
    keys("cd");
}, function (s) {
    s.n.open = false;
    keys("e");
}, function (s) {
    check("typed while a note is shown", s.i.text, "abcde");
    s.u.open = true;
    check("a note with a button", s.i.activeFocus, false);
    s.i.forceActiveFocus();
    check("does not hold the focus", s.i.activeFocus, true);
    s.u.open = false;
    check("nor give it to another", s.i.activeFocus, true);

// ---- several
    screen("property alias a: a; property alias p1: p1; property alias p2: p2; property alias b1: b1; property alias b2: b2; " +
           "property alias n: n; Button { id: a; text: 'a'; focus: true } " +
           "Popup { id: p1; Button { id: b1; text: 'p1'; focus: true } } Popup { id: p2; Button { id: b2; text: 'p2'; focus: true } } " +
           "Popup { id: n; modal: false; closeOnEscape: false; Label { text: 'note' } }");
}, function (s) {
    s.p1.open = true;
    s.p2.open = true;
    s.p1.open = false;
    check("the lower one closes", s.b2.activeFocus, true);
    s.p2.open = false;
    check("then the upper one", s.a.activeFocus, true);
    s.p1.open = true;
    s.n.open = true;
    keys("\x1b");
}, ESC_TIME, ESC_TIME, ESC_TIME, ESC_TIME, ESC_TIME, function (s) {
    check("Escape below a note", [s.p1.open, s.n.open], [false, true]);

// ---- in and out of the tree
    screen("property alias a: a; property alias b: b; property Component c: Component { Popup { Button { text: 'pop'; focus: true } } } " +
           "Button { id: a; text: 'a'; focus: true } Button { id: b; text: 'b'; focus: true }");
}, function (s) {
    s.b.forceActiveFocus();
    t.popup = s.c.createObject(null);
    t.popup.open = true;
}, function (s) {
    s.adopt(t.popup);
}, function (s) {
    check("open before it is in the tree", [t.rows().join("").indexOf("pop") > 0, s.b.activeFocus], [true, false]);
    t.popup.destroy();
}, function () {}, function (s) {
    check("destroyed when it is open", s.b.activeFocus, true);
    screen("property alias p: p; property alias k: k; property alias a: a; property int hits: 0; mouseMode: Screen.Implicit; " +
           "Button { id: a; text: 'a'; focus: true; onClicked: s.hits++ } " +
           "Stack { id: k; Label { text: 'page' } Vbox { Popup { id: p; Button { text: 'pop'; focus: true } } } }");
}, function (s) {
    s.p.open = true;
}, function (s) {
    t.click(1, 0);
}, function (s) {
    check("in a page that is not shown", [s.a.activeFocus, s.hits, t.rows()], [true, 1, ["[ a ]", "page"]]);
    s.k.currentIndex = 1;
}, function (s) {
    check("which is shown then", [s.a.activeFocus, t.rows().join("").indexOf("pop") > 0], [false, true]);
    s.k.currentIndex = 0;
}, function (s) {
    check("and hidden again", s.a.activeFocus, true);
    screen("property alias p: p; property int opened: 0; Popup { id: p; closeOnEscape: true; onOpenChanged: if (!open) open = true; " +
           "Label { text: 'must answer' } }");
}, function (s) {
    s.p.open = true;
}, function (s) {
    s.p.close();
}, function (s) {
    check("open again at once", [s.p.open, t.rows().join("").indexOf("must answer") > 0], [true, true]);
}]);
