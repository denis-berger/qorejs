// For tests that pilot a Screen in memory: one step per few frames, one document per case.
//
//   var t = require("./tui-cases.js"), check = t.check;
//   t.run([function () { t.screen("Label { text: 'x' }"); },
//          function (s) { check("drawn", t.rows(), ["x"]); }]);
Sys.setenv("QOREJS_TTY", "buffer");

var failed = 0, s = null;

exports.check = function (what, got, want) {
    got = JSON.stringify(got), want = JSON.stringify(want);
    if (got === want) return;
    failed++;
    console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want);
};
// The document of the next steps: a Screen with `body` in it, or another root.
exports.screen = function (body, root, imports) {
    if (s) s.destroy();
    s = Qt.createQmlObject("import QtQml\nimport Tui\n" + (imports || "") + "\n" + (root || "Screen") + " { id: s; " + body + " }",
                           Qt.application, "case");
    return s;
};
// What is on the screen, without the blanks at the ends.
exports.rows = function () {
    return s.inspect().replace(/\n+$/, "").split("\n").map(r => r.replace(/ +$/, ""));
};
exports.keys = function (text) { s.ttySendInput(text); };
// Columns and rows from 0, as `x` and `y` of an item.
exports.click = function (x, y) {
    var at = ";" + (x + 1) + ";" + (y + 1);
    s.ttySendInput("\x1b[<0" + at + "M\x1b[<0" + at + "m");
};
exports.press = function (button, x, y) {      // 0 left, 1 middle, 2 right
    var at = ";" + (x + 1) + ";" + (y + 1);
    s.ttySendInput("\x1b[<" + button + at + "M\x1b[<" + button + at + "m");
};
exports.wheelUp = function (x, y) { s.ttySendInput("\x1b[<64;" + (x + 1) + ";" + (y + 1) + "M"); };
exports.wheelDown = function (x, y) { s.ttySendInput("\x1b[<65;" + (x + 1) + ";" + (y + 1) + "M"); };
exports.rect = function (item) { return [item.x, item.y, item.width, item.height].join(" "); };

exports.run = function (steps) {
    (function next() {
        var step = steps.shift();
        try { step(s); } catch (e) { console.error("FAIL: " + e + "\n" + e.stack); exit(1); return; }
        if (steps.length) { setTimeout(next, 15); return; }
        if (failed) console.error(failed + " failed"); else console.log("OK");
        exit(failed ? 1 : 0);
    })();
};
