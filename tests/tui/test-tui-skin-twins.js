// "The two skins render identically": each widget without a skin, with children (its C++
// look as an item beside them) and with DefaultSkin, down to the colors.
var t = require("./tui-cases.js"), check = t.check;
var docs = {
    label: "Label { @ text: 'plain' }",
    "label with lines": "Label { @ text: 'a\\n\\nb c' }",
    "label, wrapped": "Label { @ width: 10; wrap: true; text: 'aaa bbb  ccc\\nddd eee fff'; spans: [{ start: 2, length: 9, fg: 0xff }] }",
    "label, wrapped in what is left": "Hbox { Label { text: '12345' } Label { @ Tui.fillWidth: true; wrap: true; text: 'aaa bbb ccc' } width: 13 }",
    spans: "Label { @ text: 'hello'; spans: [{ start: 1, length: 2, fg: 0xff }] }",
    button: "Button { @ focus: true; text: 'ok' }",
    "button without text": "Button { @ }",
    checkbox: "Hbox { Checkbox { @ checked: true; text: 'c' } Label { text: '|' } }",
    input: "Input { @ focus: true; width: 8; text: '日本語 world'; cursorPosition: 7 }",
    placeholder: "Input { @ width: 8; placeholderText: 'name' }",
    textedit: "TextEdit { @ focus: true; width: 6; text: 'a\\nabcdefgh\\n日本'; Component.onCompleted: s.keys = '\\x1b[B\\x1b[F' }",
    progress: "Progress { @ value: 0.37; width: 20; showPercent: true }",
    "progress in colors": "Progress { @ value: 0.6; width: 12; showPercent: true; fg: 0xff0000; bg: 0x000011; emptyChar: '日' }",
    spinner: "Spinner { @ running: false; style: Spinner.Star }",
    list: "List { @ focus: true; model: ['a', 'b', 'c']; selectedFg: 0xff; highlightRanges: [[0]]; highlightFg: 0xff00 }",
    "scrolled list": "List { @ height: 3; currentIndex: 3; prefix: '* '; model: ['a\u{1F600}', 'b', 'c', 'd'] }",
    selectionlist: "SelectionList { @ id: l; focus: true; model: ['a', 'b']; Component.onCompleted: l.toggle(1) }",
    tree: "Tree { @ focus: true; indent: 3; model: [{ label: 'a', expanded: true, children: [{ label: 'b' }] }, { label: 'c', children: [{ label: 'd' }] }] }",
    table: "Table { @ focus: true; columns: [{ header: 'Name', width: 3, key: 'n' }, { header: 'S', width: 5, key: 's' }]\n"
        + "  model: [{ n: 'x', s: { text: 'UP', fg: 0xff00, attrs: 1 } }, { n: 'abcdefgh', s: '\u{1F600}ok' }, { n: 5, s: true }, {}] }",
    "table in colors": "Table { @ focus: true; separator: ' | '; headerFg: 0xff; columns: [{ header: 'N', width: 5, key: 'n' }, { header: 'S', key: 's' }]; model: [{ n: 'x', s: 'y' }] }",
    radio: "RadioSet { focus: true; RadioButton { @ text: 'a' } RadioButton { text: 'b' } }",
    "attributes of the base": "theme: Theme { base: ({ fg: 0x111111, attrs: 1 }); selection: ({ bg: 0x445566 }) } List { @ focus: true; model: ['a', 'b'] }"
};
var steps = [];
Object.keys(docs).forEach(function (name) {
    var plain;
    function draw(what, child, skin) {
        steps.push(function () {
            t.screen("property string keys; " + skin + docs[name].replace("@", child), "Screen", "import TuiQml as Q");
        });
        steps.push(function (s) { t.keys(s.keys); });
        steps.push(function (s) {
            // Each item draws on what is there, so the last bytes are of the last state.
            s.diffEnabled = false;
            s.requestRender();
        });
        steps.push(function (s) {
            var got = [t.rows(), s.lastOutputString()];
            if (!plain) plain = got;
            check(name + ", " + what, got, plain);
        });
    }
    draw("without a skin", "", "");
    draw("with a child", "Item { visible: false }", "");
    draw("with DefaultSkin", "", "skin: Q.DefaultSkin {} ");
});

// What changes the size of a Tree, in the look of a skin.
steps.push(function () {
    t.screen("property alias w: w; skin: Q.DefaultSkin {} Hbox { Tree { id: w; model: [{ label: 'a', children: [{ label: 'b' }] }] } Label { text: '|' } }",
             "Screen", "import TuiQml as Q");
});
steps.push(function (s) { check("Tree", t.rows(), ["▸ a|"]); s.w.model = [{ label: "longer", children: [{ label: "b" }] }]; });
steps.push(function (s) { check("other labels", t.rows(), ["▸ longer|"]); s.w.indent = 8; s.w.expandAll(); });
steps.push(function (s) { check("other indent", t.rows(), ["▾ longer   |", "          b"]); });
t.run(steps);
