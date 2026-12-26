#!/usr/bin/env qorejs
// An InlineRegion and the size of the window, and of itself (review finding R10-17).
var t = require("./tui-cases.js"), check = t.check;

t.run([
function () {
    t.screen("regionHeight: 5; property string sizes; onColumnsChanged: sizes += columns + ' '; " +
             "Vbox { Repeater { model: 6; delegate: Label { text: 'r' + index + ' ' + s.columns + 'x' + s.rows } } }", "InlineRegion");
}, function (s) {
    check("at the start", t.rows().slice(0, 1), ["r0 80x24"]);
    s.ttyResize(40, 4);
}, function (s) {
    check("a small window", [t.rows(), s.regionHeight], [["r0 40x4", "r1 40x4", "r2 40x4"], 5]);
    s.ttyResize(50, 24);
}, function (s) {
    check("a large one again", [t.rows().length, t.rows()[0]], [5, "r0 50x24"]);
    check("signalled", s.sizes, "80 40 50 ");
    s.ttyResize(50, 1);
}, function (s) {
    check("one row", t.rows().length, 1);
    s.ttyResize(50, 24);
}, function (s) {
    t.before = s.ttyCapturedOutput().length;
    s.regionHeight = 6;
}, function (s) {
    var out = s.ttyCapturedOutput().slice(t.before);
    check("a higher region is drawn at once", t.rows().length, 6);
    // It moves what is above it up first: no line of the scrollback is lost.
    check("over lines of its own", out.indexOf("\x1b[24;1H\n") >= 0 && out.indexOf("\x1b[24;1H\n") < out.indexOf("r0"), true);
    t.before = s.ttyCapturedOutput().length;
    s.regionHeight = 2;
}, function (s) {
    var out = s.ttyCapturedOutput().slice(t.before);
    check("a lower one", t.rows().length, 2);
    check("takes its old rows away", out.indexOf("\x1b[19;1H\x1b[J") >= 0, true);
}]);
