// The selection of a RadioSet: before there are buttons, when they change, and who made it.
var t = require("./tui-cases.js"), check = t.check;
function state(s) { return [s.w.currentIndex, s.w.currentValue, t.rows()]; }
t.run([
    function () {
        t.screen("property alias w: w; property int n: 3; property var log: []\n"
            + "RadioSet { id: w; focus: true; currentIndex: 1; onChanged: s.log.push('changed')\n"
            + "  onCurrentIndexChanged: s.log.push(currentIndex); onCurrentValueChanged: s.log.push(currentValue)\n"
            + "  Repeater { model: s.n; delegate: RadioButton { text: 'o' + index } } }");
    },
    function (s) {
        check("a plain currentIndex", state(s), [1, "o1", ["( ) o0", "(•) o1", "( ) o2"]]);
        s.log = [];
        s.w.currentIndex = 2;
        check("changed() is not for a script", s.log, [2, "o2"]);
        s.n = 4;        // all buttons are made anew
    },
    function (s) {},
    function (s) {
        check("the same place in other buttons", state(s), [2, "o2", ["( ) o0", "( ) o1", "(•) o2", "( ) o3"]]);
        s.n = 2;
    },
    function (s) {},
    function (s) {
        check("the last one if there are fewer", state(s), [1, "o1", ["( ) o0", "(•) o1"]]);
        s.log = [];
        t.keys("\x1b[A");
    },
    function (s) { check("changed() is for a key", s.log, [0, "o0", "changed"]); s.n = 0; },
    function (s) {},
    function (s) { check("no buttons", [s.w.currentIndex, s.w.currentValue], [-1, ""]); },
    function () {
        t.screen("mouseMode: Screen.Implicit; property alias w: w; property alias a: a; property alias b: b; property int n: 0\n"
            + "RadioSet { id: w; focus: true; onChanged: s.n++; RadioButton { id: a; text: 'a' } RadioButton { id: b; text: 'b'; checked: true } }");
    },
    function (s) {
        check("one that is checked", state(s), [1, "b", ["( ) a", "(•) b"]]);
        s.b.text = "B";
        check("its text is the value", s.w.currentValue, "B");
        s.a.destroy();
    },
    function (s) {},
    function (s) {
        check("it is the first now", state(s), [0, "B", ["(•) B"]]);
        s.b.checked = false;
        check("none is checked", state(s), [-1, "", ["(•) B"]]);
        t.keys("\x1b[B");
    },
    function (s) { check("Down takes the first", [state(s), s.n], [[0, "B", ["(•) B"]], 1]); t.click(0, 0); },
    function (s) { check("a click on the same one changes nothing", s.n, 1); }
]);
