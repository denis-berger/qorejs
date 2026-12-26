// Only the left button presses a widget. The others are pressed() for who listens, and
// go on to the item around it if nobody does.
var t = require("./tui-cases.js"), check = t.check;
var widgets = {
    Button: ["Button { id: w; text: 'x'; onClicked: s.log.push('clicked')", s => 0],
    Checkbox: ["Checkbox { id: w; text: 'x'", s => s.w.checked],
    RadioButton: ["RadioButton { id: w; text: 'x'", s => s.w.checked],
    List: ["List { id: w; currentIndex: 1; model: ['x', 'y']", s => s.w.currentIndex],
    SelectionList: ["SelectionList { id: w; currentIndex: 1; model: ['x', 'y']", s => [s.w.currentIndex, s.w.selectedItems]],
    Table: ["Table { id: w; showHeader: false; currentIndex: 1; columns: [{ key: 'k' }]; model: [{ k: 'x' }, { k: 'y' }]", s => s.w.currentIndex],
    Tree: ["Tree { id: w; currentIndex: 1; model: [{ label: 'x' }, { label: 'y' }]", s => s.w.currentIndex],
    Input: ["Input { id: w; width: 9; text: 'xy'; cursorPosition: 2", s => s.w.cursorPosition],
    TextEdit: ["TextEdit { id: w; text: 'x\\ny'; Component.onCompleted: s.keys = '\\x1b[B'; focus: true", s => s.w.cursorRow]
};
var steps = [];
Object.keys(widgets).forEach(function (kind) {
    var before, get = widgets[kind][1];
    steps.push(function () {
        t.screen("mouseMode: Screen.Implicit; property string keys; property alias w: w; property var log: []\n"
            + "Vbox { onPressed: e => s.log.push('around ' + e.button); " + widgets[kind][0] + " } }");
    });
    steps.push(function (s) { t.keys(s.keys); });
    steps.push(function (s) { before = get(s); t.press(2, 0, 0); t.press(1, 0, 0); });
    steps.push(function (s) {
        check(kind + ": right and middle", [get(s), s.log], [before, ["around 2", "around 1"]]);
        s.log = [];
        s.w.pressed.connect(e => s.log.push("own " + e.button));
        t.press(2, 0, 0);
    });
    steps.push(function (s) { check(kind + ": for a menu", s.log, ["own 2"]); s.log = []; t.press(0, 0, 0); });
    steps.push(function (s) { check(kind + ": left", [JSON.stringify(get(s)) !== JSON.stringify(before), s.log], kind === "Button" ? [false, ["clicked"]] : [true, []]); });
});
t.run(steps);
