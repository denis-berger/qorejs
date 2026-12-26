// Input and TextEdit count cells, not characters: with wide ones the cursor stood in the
// middle of the text and a click hit the wrong place. A TextEdit scrolls sideways.
var t = require("./tui-cases.js"), check = t.check;
var HEAD = "mouseMode: Screen.Implicit; property alias w: w; ";
var E = "\u{1F600}";
var steps = [];
function doc(body) { steps.push(function () { t.screen(HEAD + body); }); }
function on(fn) { steps.push(fn); }
// Where the terminal has its cursor.
function cursor(s) { var m = /\x1b\[(\d+);(\d+)H[^H]*$/.exec(s.ttyCapturedOutput() + ""); return m && [m[2] - 1, m[1] - 1]; }

doc("Input { id: w; focus: true; width: 8; text: '日本語' }");
on(function (s) { t.click(3, 0); });
on(function (s) { check("a click on the second one", [s.w.cursorPosition, cursor(s)], [1, [2, 0]]); s.w.cursorPosition = 3; });
on(function (s) { check("behind the third", [s.w.scrollOffset(), cursor(s)], [0, [6, 0]]); t.keys("文字"); });
on(function (s) {
    check("it scrolls", [t.rows(), cursor(s)], [["語文字"], [6, 0]]);
    t.keys("\x7f\x7f");
});
on(function (s) { check("and back when the text gets shorter", [t.rows(), cursor(s)], [["日本語"], [6, 0]]); });

doc("Input { id: w; focus: true; width: 6; text: 'abcdefghijkl'; cursorPosition: 12 }");
on(function (s) { check("a plain cursorPosition", [s.w.cursorPosition, t.rows()], [12, ["hijkl"]]); s.w.width = 9; });
on(function (s) { check("wider", t.rows(), ["efghijkl"]); s.w.width = 4; });
on(function (s) { check("narrower", [t.rows(), cursor(s)], [["jkl"], [3, 0]]); s.w.text = "ab"; });
on(function (s) { check("a shorter text", [t.rows(), s.w.cursorPosition], [["ab"], 2]); });

doc("Input { id: w; focus: true; maximumLength: 3; text: 'ab'; cursorPosition: 2 }");
on(function (s) { t.keys(E); });
on(function (s) { check("an emoji is two for maximumLength", s.w.text, "ab"); s.w.maximumLength = 4; t.keys(E); });
on(function (s) { check("it fits", s.w.text, "ab" + E); s.w.cursorPosition = 3; check("not in the middle of it", s.w.cursorPosition, 2); });

doc("Input { id: w; focus: true; overwriteMode: true; text: '" + E + "xy' }");
on(function (s) { t.keys("a" + E); });
on(function (s) { check("overwrite one by one", [s.w.text, s.w.cursorPosition], ["a" + E + "y", 3]); });

doc("TextEdit { id: w; focus: true; overwriteMode: true; text: '" + E + "xy' }");
on(function (s) { t.keys("a" + E); });
on(function (s) { check("the same in a TextEdit", s.w.text, "a" + E + "y"); });

doc("TextEdit { id: w; focus: true; width: 6; height: 2 }");
on(function (s) { t.keys("abcdefgh"); });
on(function (s) {
    check("behind the right edge", [t.rows(), cursor(s)], [["defgh"], [5, 0]]);
    t.keys("\r12\x1b[A\x1b[F");     // Enter, Up, End
});
on(function (s) { check("all lines scroll", [t.rows(), cursor(s)], [["defgh"], [5, 0]]); t.click(1, 0); });
on(function (s) { check("a click in what is scrolled", [s.w.cursorRow, s.w.cursorCol], [0, 4]); t.keys("\x1b[H"); });
on(function (s) { check("Home", [t.rows(), cursor(s)], [["abcdef", "12"], [0, 0]]); });

doc("TextEdit { id: w; focus: true; text: 'abcdef\\r\\nx\\r\\n日本語\\n' }");
on(function (s) {
    check("CR LF", [t.rows(), s.w.lineCount, s.w.text], [["abcdef", "x", "日本語"], 4, "abcdef\nx\n日本語\n"]);
    t.keys("\x1b[C\x1b[C\x1b[C\x1b[C\x1b[B");
});
on(function (s) { check("Down to a short line", [s.w.cursorRow, s.w.cursorCol], [1, 1]); t.keys("\x1b[B"); });
on(function (s) { check("and to the cell it came from", [s.w.cursorRow, s.w.cursorCol], [2, 2]); });

doc("property int h: 4; TextEdit { id: w; focus: true; height: s.h; text: 'a\\nb\\nc\\nd\\ne\\nf' }");
on(function (s) { t.keys("\x1b[6~"); });
on(function (s) { check("a page", [s.w.cursorRow, t.rows()], [4, ["b", "c", "d", "e"]]); s.h = 2; });
on(function (s) { check("the cursor stays in view", t.rows(), ["d", "e"]); s.h = 5; });
on(function (s) { check("no empty line while some are hidden", t.rows(), ["b", "c", "d", "e", "f"]); });

// Tab is for the text, and leaves it when that is only to read.
doc("property alias b: b; TextEdit { id: w; focus: true; text: 'x' } Button { id: b; focus: true; text: 'b' }");
on(function (s) { t.keys("\t"); });
on(function (s) { check("Tab in the text", [s.w.text, s.b.activeFocus], ["    x", false]); s.w.readOnly = true; t.keys("\t"); });
on(function (s) { check("Tab with readOnly", [s.w.acceptsTab, s.b.activeFocus], [false, true]); s.w.forceActiveFocus(); s.w.readOnly = false; s.w.acceptsTab = false; t.keys("\t"); });
on(function (s) { check("Tab with acceptsTab: false", [s.w.text, s.b.activeFocus], ["    x", true]); });
t.run(steps);
