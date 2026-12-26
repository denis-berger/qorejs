#!/usr/bin/env qorejs
// Colors of the widgets set by a script, the wheel, a Popup and a RadioButton
// (plans/030-global-review.md, R14-21).
var t = require("./tui-cases.js"), check = t.check, steps = [];

[["Button", ["fg", "bg"], "text: 'x'"], ["Checkbox", ["fg", "bg"], "text: 'x'"], ["Input", ["fg", "bg"]],
 ["TextEdit", ["fg", "bg"]], ["Spinner", ["fg", "bg"]], ["Canvas", ["fg", "bg"]], ["Label", ["fg", "bg"], "text: 'x'"],
 ["RadioButton", ["fg", "bg"], "text: 'x'"], ["Progress", ["fg", "bg"]],
 ["List", ["bg", "selectedBg", "highlightBg", "highlightFg", "selectedFg"], "model: ['a', 'b']"],
 ["Table", ["headerBg", "headerFg", "bg"], "columns: [{ key: 'a', header: 'A', width: 4 }]; model: [{ a: 1 }]"]
].forEach(function (w) {
    steps.push(function () {
        t.screen(w[0] + " { id: w; width: 12; height: 3; " + (w[2] || "") + " } property alias it: w");
    }, function (s) {
        w[1].forEach(function (name) {
            var changes = 0;
            s.it[name + "Changed"].connect(function () { changes++; });
            s.it[name] = 0x112233;
            s.it[name] = 0x112233;
            check(w[0] + "." + name, [s.it[name], changes], [0x112233, 1]);
        });
    }, function () {});     // a frame with them
});

function lines(kind, more) {
    return function () {
        t.screen("mouseMode: Screen.Implicit; " + kind + " { width: 12; height: 3; " + more + " }");
    };
}
steps.push(lines("TextEdit", "readOnly: true; text: '1\\n2\\n3\\n4\\n5\\n6'"),
    function () { t.wheelDown(2, 1); }, function () {},
    function () { check("the wheel moves a TextEdit", t.rows()[0] > "1", true); t.wheelUp(2, 1); }, function () {},
    function () { check("and back", t.rows().slice(0, 3), ["1", "2", "3"]); },
    lines("List", "model: ['1', '2', '3', '4', '5', '6']"),
    function () { t.wheelDown(2, 1); }, function () {},
    function () { check("the wheel moves a List", t.rows()[2] > "  3", true); },
    function () { t.screen("Popup { id: w; open: false; Label { text: 'pop' } } property alias it: w"); },
    function (s) { s.it.toggle(); check("Popup.toggle()", s.it.open, true); },
    function (s) { check("it is there", /pop/.test(t.rows().join()), true); s.it.toggle(); check("again", s.it.open, false); },
    function () {
        t.screen("RadioSet { id: w; focus: true; RadioButton { text: 'a' } RadioButton { text: 'b' } } property alias it: w");
    },
    function () { t.keys("\x1b[B"); }, function () { t.keys(" "); },
    function (s) { check("keys in a RadioSet", [t.rows(), s.it.currentValue], [["( ) a", "(•) b"], "b"]); });
t.run(steps);
