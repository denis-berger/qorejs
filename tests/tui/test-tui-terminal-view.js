// Terminal: paging in the history, what write() takes, and keys with modifiers.
var t = require("./tui-cases.js"), check = t.check;
var PGUP = "\x1b[5;2~", PGDN = "\x1b[6;2~";
function sent(s) { var out = s.out; s.out = ""; return out; }
t.run([
    function () {
        t.screen("mouseMode: Screen.Implicit; property string out; property alias w: w\n"
            + "Terminal { id: w; focus: true; width: 8; height: 3; onInputReceived: b => s.out += b.toString() }");
    },
    function (s) {
        for (var i = 0; i < 12; ++i) s.w.write((i ? "\r\n" : "") + "l" + i);
    },
    function (s) { check("the end", t.rows(), ["l9", "l10", "l11"]); t.keys(PGDN); },
    function (s) { check("Shift+PgDn at the end", t.rows(), ["l9", "l10", "l11"]); t.keys(PGUP); },
    function (s) { check("Shift+PgUp goes back", t.rows(), ["l6", "l7", "l8"]); t.wheelUp(0, 0); },
    function (s) { check("the wheel up too", t.rows(), ["l3", "l4", "l5"]); s.w.write("\r\nnew\r\nnewer"); },
    function (s) {
        check("new lines do not move what is looked at", t.rows(), ["l3", "l4", "l5"]);
        t.wheelDown(0, 0);
    },
    function (s) { check("the wheel down", t.rows(), ["l6", "l7", "l8"]); t.keys("x"); },
    function (s) {
        check("a key goes to the end", [t.rows(), sent(s)], [["l11", "new", "newer"], "x"]);

        s.w.write("\x1b[2J\x1b[H   in  \r\n");
        check("rowText keeps an indentation", s.w.rowText(0), "   in");

        s.w.write(new Uint8Array([0x41, 0x42]));
        s.w.write(new Uint8Array([0x30, 0x43, 0x44, 0x31]).subarray(1, 3));
        s.w.write(new Uint8Array([0x45]).buffer);
        check("typed arrays", s.w.rowText(1), "ABCDE");
        s.w.write([0x46]);      // a warning
        check("what is no bytes", s.w.rowText(1), "ABCDE");

        t.keys("\x1b[3~\x1b[3;5~\x1b[2;3~\x1b[5;5~\x1b[15~\x1b[15;2~\x1b[1;5C");
    },
    function (s) {
        check("modifiers", sent(s).split("\x1b").slice(1),
              ["[3~", "[3;5~", "[2;3~", "[5;5~", "[15~", "[15;2~", "[1;5C"]);
    }
]);
