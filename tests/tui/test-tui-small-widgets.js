// What Button, Checkbox, Progress and Spinner draw, and when a Spinner does.
var t = require("./tui-cases.js"), check = t.check;
t.run([
    function () {
        t.screen("Hbox { Button { } Label { text: '|' } Checkbox { text: 'c' } Label { text: '|' } Progress { value: 0.5; filledChar: '日'; emptyChar: '日' } }");
    },
    function (s) { check("no text, no room to spare, no wide bar", t.rows(), ["[  ]|[ ] c|█████░░░░░"]); },
    function () { t.screen("Hbox { theme: Theme { unicode: false } Spinner { running: false } Spinner { running: false; style: Spinner.Star } }"); },
    function (s) { check("without unicode", t.rows(), ["||"]); },
    function () {
        t.screen("property int n: 0; property alias w: w; property alias v: v\n"
            + "ScrollView { id: v; height: 2; showScrollBar: false; Vbox { Spinner { id: w; interval: 1; onFrameIndexChanged: s.n++ } Label { text: 'a' } Label { text: 'b' } } }");
    },
    function (s) {}, function (s) {},
    function (s) { check("it turns", s.n > 1, true); s.w.visible = false; },
    function (s) {}, function (s) { s.n = 0; }, function (s) {}, function (s) {},
    function (s) { check("not while hidden", s.n, 0); s.w.visible = true; },
    function (s) {}, function (s) {},
    function (s) { check("again", s.n > 1, true); s.v.scrollY = 1; },
    function (s) {}, function (s) { s.n = 0; }, function (s) {}, function (s) {},
    function (s) { check("not while it is scrolled away", s.n, 0); s.v.scrollY = 0; },
    function (s) {}, function (s) {},
    function (s) { check("and again", s.n > 1, true); s.w.running = false; },
    function (s) { s.n = 0; }, function (s) {},
    function (s) { check("stopped", s.n, 0); }
]);
