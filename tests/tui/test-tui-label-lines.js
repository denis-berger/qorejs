// The rows of a Label: one for each line of its text, also without `wrap`.
var t = require("./tui-cases.js"), check = t.check;
var steps = [];
function doc(body) { steps.push(function () { t.screen("property alias w: w; property var log: []; " + body); }); }
function on(fn) { steps.push(fn); }

doc("Label { id: w; text: 'one\\r\\ntwo\\n\\nfour'; onLineCountChanged: s.log.push(lineCount) } Label { text: 'next' }");
on(function (s) {
    check("without wrap", [t.rows(), s.w.lineCount, s.log], [["one", "two", "", "four", "next"], 4, [4]]);
    s.w.text = "x";
});
on(function (s) { check("one again", [t.rows(), s.w.lineCount], [["x", "next"], 1]); });

doc("Label { id: w; width: 9; wrap: true; text: '  in dent it\\nx  y\\n   \\n            far' }");
on(function (s) {
    check("the indentation stays if a word fits behind it", t.rows(), ["  in dent", "it", "x  y", "", "far"]);
    s.w.text = "日本語日本語";
});
on(function (s) { check("wide characters", t.rows(), ["日本語日", "本語"]); });

doc("Label { id: w; text: 'ab\\ncd'; spans: [{ start: 1, length: 3, attrs: 16 }, { start: 4, length: 2147483647, fg: 0xff }] }");
on(function (s) {
    var out = s.ttyCapturedOutput() + "";
    check("spans over the end of a line", [/a\x1b\[0;7mb/.test(out), /\x1b\[0;7mc/.test(out)], [true, true]);
    check("one to the end", /c\x1b\[0;[1-9][0-9;]*md/.test(out), true);
});

// lineCount belongs to the layout that is done: a handler may change the tree.
doc("Label { id: w; width: 8; wrap: true; text: 'a'; onLineCountChanged: { r.model = lineCount; m.text = 'lines ' + lineCount } } Label { id: m } Repeater { id: r; model: 0; delegate: Label { text: 'r' + index } }");
on(function (s) { s.w.text = "aaa bbb ccc"; });
on(function (s) { check("a handler of lineCountChanged", t.rows(), ["aaa bbb", "ccc", "lines 2", "r0", "r1"]); });

doc("Label { id: w; markup: '[fg=#f80]a[/][bg=0a0]b[/][fg=#12]c[/][fg=+12345]d' }");
on(function (s) {
    check("a color of three digits, and what is none",
          [s.w.text, s.w.spans.map(a => [a.start, a.length, a.fg, a.bg])],
          ["ab[fg=#12]c[/][fg=+12345]d", [[0, 1, 0xff8800, undefined], [1, 1, undefined, 0x00aa00]]]);
});
t.run(steps);
