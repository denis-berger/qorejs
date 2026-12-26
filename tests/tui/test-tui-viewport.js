// ScrollView: what is in it is drawn as anywhere else, `scrollY` is what a script asked for
// as soon as the content is there, and the view follows the focus.
var t = require("./tui-cases.js"), check = t.check;
var steps = [];
function doc(body) { steps.push(function () { t.screen("property alias w: w; property var log: []; " + body); }); }
function on(fn) { steps.push(fn); }
function lines(n) { return "Repeater { model: " + n + "; delegate: Label { text: 'l' + index } }"; }

doc("ScrollView { id: w; showScrollBar: false; width: 9; height: 5; Vbox { Vbox { border: true; width: 6; Label { text: 'in' } } Popup { id: p; open: true; focus: true; padding: 0; width: 5; height: 3; Label { text: 'pop' } } Label { text: 'after' } } }");
on(function (s) {
    var rows = t.rows();
    check("a border, and no Popup, in the content", rows.slice(0, 4), ["┌────┐", "│in  │", "└────┘", "after"]);
    check("one Popup on the screen", rows.filter(r => /pop/.test(r)).length, 1);
});

doc("property int n: 3; ScrollView { id: w; scrollY: 4; showScrollBar: false; width: 9; height: 3; onScrollYChanged: s.log.push(scrollY); Vbox { " + lines("s.n") + " } }");
on(function (s) { check("more than there is", [s.w.scrollY, t.rows()], [0, ["l0", "l1", "l2"]]); s.n = 9; s.w.scrollY = 99; });
on(function (s) {
    check("to the end of lines that were just added", [s.w.scrollY, t.rows()], [6, ["l6", "l7", "l8"]]);
    s.log = [];
    s.w.scrollY = 99;
    check("no signal without a change", s.log, []);
    s.n = 4;
});
on(function (s) { check("a shorter content moves it", [s.w.scrollY, s.log, t.rows()], [1, [1], ["l1", "l2", "l3"]]); });

doc("ScrollView { id: w; scrollY: 4; showScrollBar: false; width: 9; height: 3; Vbox { " + lines(9) + " } }");
on(function (s) { check("a plain scrollY", [s.w.scrollY, t.rows()], [4, ["l4", "l5", "l6"]]); });

// Tab goes through all of them, and arrows and scripts move the view too.
doc("mouseMode: Screen.Implicit; property alias a: a; property alias c: c; property alias d: d\n"
    + "ScrollView { id: w; focus: true; showScrollBar: false; width: 9; height: 3; Vbox { Button { id: a; focus: true; text: 'a' } " + lines(4) + " Button { id: c; focus: true; text: 'c' } " + lines(2)
    + " ScrollView { height: 2; showScrollBar: false; Vbox { " + lines(3) + " Button { id: d; focus: true; text: 'd' } } } } }");
on(function (s) { s.a.forceActiveFocus(); t.keys("\t"); });
on(function (s) { check("Tab to one below the edge", [s.c.activeFocus, s.w.scrollY, t.rows()], [true, 3, ["l2", "l3", "[ c ]"]]); t.keys("\x1b[Z"); });
on(function (s) { check("back", [s.a.activeFocus, s.w.scrollY], [true, 0]); s.d.forceActiveFocus(); });
on(function (s) { check("in a view in the view", [s.w.scrollY, t.rows()], [7, ["l1", "l2", "[ d ]"]]); t.wheelUp(0, 0); });
on(function (s) { check("the wheel scrolls away from it", [s.d.activeFocus, s.w.scrollY], [true, 4]); s.d.forceActiveFocus(); });
on(function (s) { check("asked for again", s.w.scrollY, 7); });

doc("ScrollView { id: w; showScrollBar: false; width: 9; height: 2; Vbox { " + lines(5) + " Button { focus: true; text: 'a' } } }");
on(function (s) { check("a document starts at its top", s.w.scrollY, 0); });

doc("mouseMode: Screen.Implicit; property alias l: l; ScrollView { id: w; showScrollBar: false; width: 9; height: 3; Vbox { List { id: l; focus: true; model: ['a', 'b', 'c', 'd', 'e', 'f'] } } }");
on(function (s) { s.w.scrollY = 2; });
on(function (s) { t.click(2, 1); });
on(function (s) { check("one that is larger stays where it is", [s.l.currentIndex, s.w.scrollY], [3, 2]); });

// The scroll bar has a column of its own, while there is one (R15-7).
doc("property int n: 5; property alias i: i; ScrollView { id: w; width: 6; height: 3; Vbox { id: i; Tui.fillWidth: true; Repeater { model: s.n; delegate: Label { text: 'abcde' + index } } } }");
on(function (s) { check("beside the content", [s.i.width, t.rows()], [5, ["abcde█", "abcde█", "abcde"]]); s.w.showScrollBar = false; });
on(function (s) { check("no bar", [s.i.width, t.rows()], [6, ["abcde0", "abcde1", "abcde2"]]); s.w.showScrollBar = true; });
on(function (s) { check("again", s.i.width, 5); s.n = 3; });
on(function (s) { check("not needed any more", [s.i.width, t.rows()], [6, ["abcde0", "abcde1", "abcde2"]]); s.n = 4; });
on(function (s) { check("needed again", s.i.width, 5); s.w.height = 4; });
on(function (s) { check("a higher view", [s.i.width, t.rows().length], [6, 4]); });
// Text that needs the bar only because of the bar gets none.
doc("property alias i: i; ScrollView { id: w; width: 6; height: 2; Vbox { id: i; Tui.fillWidth: true; Label { wrap: true; Tui.fillWidth: true; text: 'aaa bb cc' } } }");
on(function (s) { check("text that just fits", [s.i.width, t.rows()], [6, ["aaa bb", "cc"]]); });

// The content was drawn as a whole into a buffer of its size.
doc("ScrollView { id: w; width: 9; height: 3; contentWidth: 70000; contentHeight: 70000; Vbox { " + lines(3) + " } }");
on(function (s) { check("a content of any size", t.rows()[1], "l1"); s.w.scrollY = 69000; });
on(function (s) { check("scrolled far", s.w.scrollY, 69000); });

// Canvas
doc("property int h: 3; Canvas { id: w; width: 8; height: s.h; fg: 0x112233; Component.onCompleted: { w.clear(); drawText(2, 1, 'draw'); drawCell(0, 0, '*'); drawCell(1, 0, 0x2b); drawCell(2, 0, '日', 0xff0000); drawText(0, 3, 'below') } Label { x: 5; y: 2; text: 'on' } }");
on(function (s) {
    check("a Canvas", t.rows(), ["*+日", "  draw", "     on"]);
    check("its color", /\x1b\[0;[1-9][0-9;]*mdraw/.test(s.ttyCapturedOutput() + ""), true);
    s.h = 4;
});
on(function (s) { check("the drawing stays when the size changes", t.rows(), ["*+日", "  draw", "     on", "below"]); s.w.clear(); });
on(function (s) { check("until it is cleared", t.rows(), ["", "", "     on"]); s.w.drawText(-2, 0, "abcd"); s.w.drawText(0, -1, "x"); s.w.drawText(1e9, 1e9, "x"); });
on(function (s) { check("beside it", t.rows(), ["cd", "", "     on"]); });
t.run(steps);
