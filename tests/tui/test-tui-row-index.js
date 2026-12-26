// The current row of List, SelectionList, Table and Tree: a plain value is set before the
// model is, and the row was clamped to a model that was not there. It stays in view, also
// when the window gets lower, and no lines are empty while rows are hidden above.
var t = require("./tui-cases.js"), check = t.check;
var steps = [];
function letters(n) { return Array.from({ length: n }, (_, i) => String.fromCharCode(97 + i)); }
var kinds = {
    List: { of: n => letters(n), row: (c, cur) => (cur ? "> " : "  ") + c, more: "" },
    SelectionList: { of: n => letters(n), row: c => "[ ] " + c, more: "" },
    Table: { of: n => letters(n).map(c => ({ k: c })), row: c => c,
             more: "showHeader: false; columns: [{ key: 'k', width: 3 }]; " },
    Tree: { of: n => letters(n).map(c => ({ label: c })), row: c => "  " + c, more: "" }
};
Object.keys(kinds).forEach(function (kind) {
    var k = kinds[kind];
    function rows(from, to, current) {
        return letters(to).slice(from).map((c, i) => k.row(c, from + i === current));
    }
    function view(s) { return [s.w.currentIndex, s.w.scrollOffset(), t.rows()]; }
    steps.push(function () {
        t.screen("property alias w: w; property int moved: 0; " + kind + " { id: w; currentIndex: 2; " + k.more
            + "model: " + JSON.stringify(k.of(3)) + "; onCurrentIndexChanged: s.moved++ }");
    });
    steps.push(function (s) {
        check(kind + ": a plain currentIndex", view(s), [2, 0, rows(0, 3, 2)]);
        s.w.currentIndex = 9;
        check(kind + ": beyond the end", s.w.currentIndex, 2);
        s.w.model = [];
        check(kind + ": no rows", s.w.currentIndex, 0);
        s.w.currentIndex = 1;
        s.w.model = k.of(3);
        check(kind + ": asked for before there are rows", s.w.currentIndex, 1);
        s.moved = 0;
        s.w.model = k.of(2);
        check(kind + ": it is still there, no signal", [s.w.currentIndex, s.moved], [1, 0]);
    });
    steps.push(function () {
        t.screen("property alias w: w; property int h: 6; " + kind + " { id: w; height: s.h; currentIndex: 7; "
            + k.more + "model: " + JSON.stringify(k.of(8)) + " }");
    });
    steps.push(function (s) {
        check(kind + ": in view from the start", view(s), [7, 2, rows(2, 8, 7)]);
        s.w.currentIndex = 5;
        s.h = 3;
    });
    steps.push(function (s) {
        check(kind + ": in view in a lower window", view(s), [5, 3, rows(3, 6, 5)]);
        s.h = 7;
    });
    steps.push(function (s) {
        check(kind + ": no empty lines in a higher one", view(s), [5, 1, rows(1, 8, 5)]);
        s.w.model = k.of(4);
    });
    steps.push(function (s) {
        check(kind + ": all of a shorter model", view(s), [3, 0, rows(0, 4, 3)]);
    });
});
steps.push(function () {
    t.screen("property alias w: w; property int n: 0; SelectionList { id: w; model: ['a', 'b']; onSelectionChanged: s.n++ }");
});
steps.push(function (s) {
    s.w.toggle(1);
    s.w.model = ["a", "x"];
    check("another selected text is told", [s.w.selectedItems, s.n], [["x"], 2]);
    s.w.model = ["y", "x"];
    check("the same one is not", s.n, 2);
});
steps.push(function () {
    t.screen("property alias w: w; property var log: []; List { id: w; model: ['a', 'b']; currentIndex: 1\n"
        + "onModelChanged: s.log.push('model ' + currentItem); onCountChanged: s.log.push('count ' + currentItem)\n"
        + "onCurrentIndexChanged: s.log.push('index ' + currentItem); onCurrentItemChanged: s.log.push('item ' + currentItem) }");
});
steps.push(function (s) {
    s.log = [];
    s.w.model = ["x"];
    check("all is as it will be when the first signal comes", s.log, ["model x", "count x", "index x", "item x"]);
});
t.run(steps);
