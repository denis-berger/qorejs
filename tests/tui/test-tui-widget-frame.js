// `border` and `padding` are around what a widget draws. They were drawn over it, or took
// room while the content stayed where it was, and a click hit the row below.
var t = require("./tui-cases.js"), check = t.check;
var HEAD = "mouseMode: Screen.Implicit; hardwareCursor: false; property alias w: w; ";
var steps = [];
function drawn(what, body, want, then) {
    steps.push(function () { t.screen(HEAD + body.replace(/^(property [^;]*; )?/, "$1Hbox { ") + " }"); });
    steps.push(function (s) { check(what, t.rows(), want); if (then) then(s); });
}
function later(fn) { steps.push(fn); }

drawn("Label", "Label { id: w; border: true; text: 'one\\ntwo' }",
      ["┌───┐", "│one│", "│two│", "└───┘"]);
drawn("Label with padding", "Label { id: w; padding: 1; text: 'one' }", ["", " one"]);
drawn("Label with both, wrapped", "Label { id: w; border: true; padding: 1; width: 9; wrap: true; text: 'one two' }",
      ["┌───────┐", "│       │", "│ one   │", "│ two   │", "│       │", "└───────┘"]);
drawn("Button", "Button { id: w; border: true; text: 'ok' }", ["┌──────┐", "│[ ok ]│", "└──────┘"]);
drawn("Checkbox", "Checkbox { id: w; border: true; checked: true; text: 'c' }", ["┌─────┐", "│[✓] c│", "└─────┘"]);
drawn("RadioButton", "RadioButton { id: w; border: true; text: 'r' }", ["┌─────┐", "│( ) r│", "└─────┘"]);
drawn("Progress", "Progress { id: w; border: true; value: 0.5 }", ["┌──────────┐", "│█████░░░░░│", "└──────────┘"]);
drawn("Spinner", "Spinner { id: w; border: true; running: false; style: Spinner.Line }", ["┌─┐", "│|│", "└─┘"]);
drawn("Table", "Table { id: w; border: true; columns: [{ header: 'H', key: 'k', width: 3 }]; model: [{ k: 'a' }, { k: 'b' }] }",
      ["┌───┐", "│H  │", "│a  │", "│b  │", "└───┘"], function (s) { t.click(1, 3); });
later(function (s) { check("a click on a row of the Table", s.w.currentIndex, 1); });
drawn("Tree", "Tree { id: w; border: true; model: [{ label: 'a', expanded: true, children: [{ label: 'b' }] }] }",
      ["┌─────┐", "│▾ a  │", "│    b│", "└─────┘"], function (s) { t.click(1, 1); });
later(function (s) { check("a click on the glyph of the Tree", s.w.count, 1); });

drawn("Input", "Input { id: w; border: true; focus: true; width: 8; text: 'hello' }",
      ["┌──────┐", "│hello │", "└──────┘"], function (s) { t.click(3, 1); });
later(function (s) {
    check("a click in the Input", s.w.cursorPosition, 2);
    s.hardwareCursor = true;
});
later(function (s) { check("the cursor is at that cell", /\x1b\[2;4H[^H]*$/.test(s.ttyCapturedOutput()), true); });

drawn("TextEdit", "TextEdit { id: w; border: true; focus: true; width: 6; height: 4; text: 'a\\nb\\nc' }",
      ["┌────┐", "│a   │", "│b   │", "└────┘"], function (s) { t.keys("\x1b[6~"); });
later(function (s) {
    check("one page further in the TextEdit", [s.w.cursorRow, t.rows()[2]], [2, "│c   │"]);
});

drawn("List of three in a box for two", "List { id: w; border: true; height: 4; model: ['a', 'b', 'c'] }",
      ["┌───┐", "│> a│", "│  b│", "└───┘"], function (s) { s.w.currentIndex = 2; });
later(function (s) {
    check("the last row can be seen", t.rows(), ["┌───┐", "│  b│", "│> c│", "└───┘"]);
    t.click(2, 1);
});
later(function (s) { check("a click on the first row that is seen", s.w.currentIndex, 1); });

drawn("a widget with children", "List { id: w; border: true; model: ['a']; Label { text: 'x' } }",
      ["┌────┐", "│> ax│", "└────┘"]);

drawn("SelectionList with padding", "SelectionList { id: w; padding: 1; model: ['a', 'b'] }", ["", " [ ] a", " [ ] b"],
      function (s) { t.click(1, 2); });
later(function (s) { check("a click with padding", s.w.selectedItems, ["b"]); });

drawn("Terminal", "Terminal { id: w; border: true; width: 7; height: 4; Component.onCompleted: write('abc\\r\\nde') }",
      ["┌─────┐", "│abc  │", "│de   │", "└─────┘"]);
drawn("ScrollView", "property alias b: b; ScrollView { id: w; border: true; padding: 1; width: 9; height: 6; contentWidth: 9; Vbox { Label { text: 'a' } Label { text: 'b' } Button { id: b; text: 'c' } } }",
      ["┌───────┐", "│       │", "│ a   █ │", "│ b   ▀ │", "│       │", "└───────┘"],
      function (s) { s.b.clicked.connect(() => s.w.scrollX = 1); s.w.scrollY = 1; });
later(function (s) { t.click(1, 3); t.click(2, 4); });
later(function (s) { check("beside the content", s.w.scrollX, 0); t.click(2, 3); });
later(function (s) { check("a click in the content", s.w.scrollX, 1); });
drawn("a plain Item draws on its whole rectangle",
      "Item { id: w; border: true; width: 5; height: 3; onPaintRequested: p => p.fill('.') }",
      ["┌───┐", "│...│", "└───┘"]);
t.run(steps);
