// The cursor of a Tree stays on its node when branches above it open or close.
var t = require("./tui-cases.js"), check = t.check;
var MODEL = "[{ label: 'a', children: [{ label: 'a1' }, { label: 'a2' }] }, { label: 'b', children: [{ label: 'b1', children: [{ label: 'b11' }] }] }, { label: 'c' }]";
function deep(n) { var node = { label: "end" }; while (n--) node = { label: "n", expanded: true, children: [node] }; return [node]; }
t.run([
    function () {
        t.screen("mouseMode: Screen.Implicit; property alias w: w; property var log: []\n"
            + "Tree { id: w; focus: true; model: " + MODEL + "; onCurrentIndexChanged: s.log.push(currentIndex)\n"
            + "  onCurrentNodeChanged: s.log.push(currentNode.label) }");
    },
    function (s) {
        s.w.expandAll();
        s.w.currentIndex = 5;
        check("on b11", s.w.currentNode.label, "b11");
        s.log = [];
        s.w.collapse(0);
        check("a branch above closes", s.log, [3]);
        s.w.expand(0);
        check("and opens", [s.log, s.w.currentNode.label], [[3, 5], "b11"]);
        s.log = [];
        s.w.collapse(3);
        check("its own closes: on the nearest that is left", s.log, [3, "b"]);
        s.w.collapseAll();
        check("all close", [s.w.currentIndex, s.w.currentNode.label], [1, "b"]);

        s.w.expand(0);
        s.w.model = JSON.parse(JSON.stringify(s.w.model));
        check("the same nodes again: what is open stays open", s.w.count, 5);
        s.w.model = deep(300);
        check("no limit to the depth", s.w.count, 301);
    },
    // A handler that gives other rows while a click is being worked on.
    function () {
        t.screen("mouseMode: Screen.Implicit; property alias w: w; Tree { id: w; model: " + MODEL
            + "; onCurrentIndexChanged: if (currentIndex === 1) model = [{ label: 'x' }] }");
    },
    function (s) { t.click(0, 1); },
    function (s) { check("rows that are gone", [s.w.count, t.rows()], [1, ["  x"]]); }
]);
