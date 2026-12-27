#!/usr/bin/env qorejs
// A Repeater with an array keeps a row as long as its entry is there (plans/done/032-repeater-keeps-delegates.md):
// text, cursor, focus and own properties go where the entry goes. With a number it makes
// all rows anew. The cases run in a child, whose warnings are compared as well.
if (argv[1] !== "cases") {
    var p = new QProcess();
    p.start("/proc/self/exe", [__filename, "cases"]);
    p.waitForFinished(20000);
    var out = p.readAllStandardOutput().toString(), err = p.readAllStandardError().toString();
    var want = ["Tui: Repeater key '7' appears twice — the last row wins",
                "Tui: Repeater row 1 has no 'id' — matched by position",
                "Tui: Repeater.model must be an array or a count"].join("\n") + "\n";
    if (p.exitCode() !== 0 || out !== "OK\n" || err !== want)
        console.error("FAIL: exit code " + p.exitCode() + "\n" + out + err + "--- expected on stderr:\n" + want);
    exit(p.exitCode() === 0 && out === "OK\n" && err === want ? 0 : 1);
} else {
    cases();
}

function cases() {
var t = require("./tui-cases.js"), check = t.check, keys = t.keys, rows = t.rows;
var id = 0;
function ids() { return Array.prototype.slice.call(arguments).map(i => ({ id: i })); }
function without(list, id) { return list.filter(e => e.id !== id); }

// `own` is a property of the row, set by hand; `made` counts rows.
var FORM = "property int made: 0; property int gone: 0; property var row2; property var list; Vbox { Repeater { id: r; keyField: 'id'; model: s.list; delegate: Hbox { " +
    "id: h; property int own: 0; Label { text: index + ':' + modelData.id + (modelData.t || '') + ' ' + h.own + ' ' } " +
    "Input { width: 6; focus: true } Button { text: 'x'; focus: true; onClicked: s.list = s.list.filter(e => e !== modelData) } " +
    "Component.onCompleted: { s.made++; if (modelData.id === 2) s.row2 = h } Component.onDestruction: s.gone++ } } } property alias r: r; ";
function made(s) { var n = [s.made, s.gone]; s.made = s.gone = 0; return n; }
var B = "[ x ]", E = "      ";

t.run([
// ---- the state of a row goes with its entry
function () { t.screen(FORM).list = ids(1, 2, 3); },
function (s) { s.row2.children[1].forceActiveFocus(); },
function () { keys("abc\x1b[D"); },
function (s) {
    s.row2.own = 5;
    made(s);
    s.list = s.list.concat(ids(4));
},
function (s) {
    check("one more at the end", [rows(), made(s)],
          [["0:1 0 " + E + B, "1:2 5 abc   " + B, "2:3 0 " + E + B, "3:4 0 " + E + B], [1, 0]]);
    s.list = ids(0).concat(s.list);
},
function (s) {
    check("one more at the front", [rows().slice(0, 3), made(s)],
          [["0:0 0 " + E + B, "1:1 0 " + E + B, "2:2 5 abc   " + B], [1, 0]]);
    s.list = s.list.slice().reverse();
    keys("X");
},
function (s) {
    check("reversed, and typed on at the cursor", [rows()[2], rows()[4], made(s)], ["2:2 5 abXc  " + B, "4:0 0 " + E + B, [0, 0]]);
    s.list = without(s.list, 2).concat(ids(2));
},
function (s) {
    check("to the end, with another object", [rows()[4], made(s)], ["4:2 5 abXc  " + B, [0, 0]]);
    s.list = s.list.slice(3);
    keys("Y");
},
function (s) {
    check("three others go", [rows(), made(s)], [["0:0 0 " + E + B, "1:2 5 abXYc " + B], [0, 3]]);
    s.list = s.list.map(e => e.id === 2 ? { id: 2, t: "!" } : e);
},
function (s) {
    check("its entry changes", [rows()[1], made(s), s.r.count], ["1:2! 5 abXYc " + B, [0, 0], 2]);
    s.list = [];
},
function (s) {
    check("empty", [rows(), made(s), s.r.count], [[""], [0, 2], 0]);
    s.list = ids(2);
},
function (s) {
    check("it comes back as a new one", [rows(), made(s)], [["0:2 0 " + E + B], [1, 0]]);

// ---- the focus when its row goes: the same item of the row that takes the place
    s.list = ids(1, 2, 3, 4);
},
function (s) {
    s.row2.children[2].forceActiveFocus();
    keys("\r");
},
function (s) {
    check("a row removes itself", rows().map(r => r[2]), ["1", "3", "4"]);
    keys("\r");
},
function (s) {
    check("and the next one after it", rows().map(r => r[2]), ["1", "4"]);
    keys("\r");
},
function (s) {
    keys("\r");
},
function (s) {
    check("the last ones, backwards", rows(), [""]);

// ---- which row is which
    s.list = [{ id: 7, t: "a" }, { id: 8 }, { id: 7, t: "b" }];
},
function (s) {
    check("a key twice", rows().map(r => r.slice(0, 5)), ["0:8 0", "1:7b "]);
    made(s);
    s.list = [{ id: 7 }, { t: "no key" }, "text"];
},
function (s) {
    check("no key", [rows().length, made(s)], [3, [2, 1]]);
    s.list = [{ id: 7 }, { t: "still none" }];
},
function (s) {
    check("no key: by position", [rows()[1].slice(0, 23), made(s)], ["1:undefinedstill none 0", [0, 1]]);
    s.r.keyField = "t";
},
function (s) {
    check("another keyField", made(s), [2, 2]);
    s.r.keyField = "";
    s.list = [];
    s.list = ids(1, 2);
},
function (s) {
    made(s);
    s.row2.own = 9;
    s.list = ids(0, 1, 2);
},
function (s) {
    check("no keyField: by position", [rows().map(r => r.slice(0, 5)), made(s)], [["0:0 0", "1:1 9", "2:2 0"], [1, 0]]);
    s.list = undefined;
},
function (s) {
    check("no model", [rows(), s.r.count], [[""], 0]);

// ---- a number
    t.screen("property real n: 2.7; property int made: 0; property int told: 0; property alias r: r; Vbox { Repeater { id: r; model: s.n; onModelChanged: s.told++; " +
             "delegate: Label { text: 'n' + index + modelData; Component.onCompleted: s.made++ } } }");
},
function (s) {
    check("a count", [rows(), s.r.model, s.made, s.told], [["n00", "n11"], 2, 2, 1]);
    s.n = 2.2;
    check("the same count", [s.made, s.told], [2, 1]);
    s.n = 3;
},
function (s) {
    check("another count makes all anew", [rows().length, s.made], [3, 5]);
    s.r.model = ["a", "b"];
},
function (s) {
    check("an array instead", [rows(), s.made], [["n0a", "n1b"], 7]);
    s.r.model = ["a", "c", "d"];
},
function (s) {
    check("and another array", [rows(), s.made], [["n0a", "n1c", "n2d"], 8]);
    s.n = 1;
    s.r.model = 1;
},
function (s) {
    check("a number again", [rows(), s.made], [["n00"], 9]);
    s.r.model = "text";
},
function (s) {
    check("text is no model", rows(), [""]);

// ---- `required property`, also with a type
    t.screen("property var l: ['a', 'b']; property var o: [{ t: 'x' }]; property list<string> q: ['p']; Vbox { " +
             "Repeater { model: s.l; delegate: Label { required property string modelData; required property int index; text: 's' + index + modelData } } " +
             "Repeater { model: s.o; delegate: Label { required property var modelData; text: 'v' + modelData.t } } " +
             "Repeater { model: s.q; delegate: Label { text: 'q' + modelData } } " +
             "Repeater { model: 2; delegate: Label { required property int index; text: 'n' + index } } " +
             "Repeater { model: s.l; delegate: Hbox { property var outer: modelData; Repeater { model: [1, 2]; delegate: Label { text: outer + modelData } } } } }");
},
function (s) {
    check("declared by the delegate", rows(), ["s0a", "s1b", "vx", "qp", "n0", "n1", "a1a2", "b1b2"]);
    s.l = ["b", "c"]; s.o = [{ t: "y" }]; s.q = ["r"];
},
function (s) {
    check("and after a change", rows(), ["s0b", "s1c", "vy", "qr", "n0", "n1", "b1b2", "c1c2"]);

// ---- a model that changes while rows are made or read their data; bindings of a row that went
    t.screen("property alias r: r; Vbox { Repeater { id: r; keyField: 'id'; model: [{ id: 1 }, { id: 2 }, { id: 3 }]; delegate: Label { " +
             "property string t: modelData.id.toString(); text: index + ':' + t + (modelData.t || ''); " +
             "Component.onCompleted: if (modelData.id === 2) r.model = r.model.filter(e => e.id !== 2).concat([{ id: 4 }]); " +
             "onTextChanged: if (modelData.t === 'go') r.model = r.model.filter(e => e.t !== 'go') } } }");
},
function () {},
function (s) {
    check("while a row is made", rows(), ["0:1", "1:3", "2:4"]);
    s.r.model = [{ id: 4 }, { id: 3, t: "go" }, { id: 1, t: "go" }, { id: 5 }];
},
function () {},
function (s) {
    check("while a row reads its data", rows(), ["0:4", "1:5"]);
    s.r.model = null;
},
function (s) {
    check("null", rows(), [""]);

// ---- containers that know their children, and a skin
    t.screen("property var l: ['a', 'b', 'c']; property alias k: k; property alias set: set; Stack { id: k; currentIndex: 1; Repeater { keyField: 'x'; model: [{ x: 'p' }, { x: 'q' }].concat(s.l.length > 3 ? [{ x: 'r' }] : []).reverse(); " +
             "delegate: Label { text: 'page ' + modelData.x } } } RadioSet { id: set; Repeater { keyField: 'v'; model: s.l.map(e => ({ v: e })); delegate: RadioButton { text: modelData.v } } }");
},
function (s) {
    s.set.currentIndex = 1;
    check("before", [rows().slice(0, 1), s.set.currentValue, s.k.count], [["page p"], "b", 2]);
    s.l = ["d", "c", "b", "a"];
},
function (s) {
    check("Stack: the page at the index", [rows()[0], s.k.count], ["page q", 3]);
    check("RadioSet: the selected one", [s.set.currentValue, s.set.currentIndex, rows().slice(1)], ["b", 2, ["( ) d", "( ) c", "(•) b", "( ) a"]]);
    t.screen("skin: Q.DefaultSkin {} property var l: [1, 2, 3]; Vbox { Repeater { keyField: ''; model: s.l; delegate: Button { text: 'b' + modelData } } }", "", "import TuiQml as Q\n");
},
function (s) {
    check("with a skin", rows(), ["[ b1 ]", "[ b2 ]", "[ b3 ]"]);
    s.l = [3, 1, 2, 4];
},
function (s) {
    check("with a skin, after a change", rows(), ["[ b3 ]", "[ b1 ]", "[ b2 ]", "[ b4 ]"]);

// ---- many changes take no memory
    t.screen("property var list: []; property int from: 0; Vbox { Repeater { keyField: 'id'; model: s.list; delegate: Hbox { Label { text: modelData.id } Input { width: 5 } } } }");
}
].concat(Array.from({ length: 40 }, (_, round) => function (s) {
    for (var i = 0; i < 100; i++)
        s.list = s.list.slice(s.list.length > 20 ? 2 : 0).concat(ids(++id, ++id)).reverse();
    gc();
    if (round === 20) s.from = kib();
}), function (s) {
    var grown = kib() - s.from;
    check("memory", grown < 1500 ? "bounded" : "grew by " + grown + " KiB", "bounded");
}));
function kib() {
    var f = new QFile("/proc/self/statm");
    f.open(QIODevice.ReadOnly);
    var m = f.readAll().toString();
    f.close();
    return m.split(" ")[1] * 4;
}
}
