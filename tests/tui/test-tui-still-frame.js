#!/usr/bin/env qorejs
// A render that changes nothing one can see sends nothing to the terminal: an animation on a
// hidden page went out as some bytes 13 times a second, over a network, too.
Sys.setenv("QOREJS_TTY", "buffer");
var comp = Qt.createComponent("file://" + __dirname + "/fixtures/still-frame.qml");
if (comp.status === 3) { console.error(comp.errorString()); exit(1); }
var ui = comp.createObject(null), at = 0, failed = 0;

function sent() {
    var all = ui.ttyCapturedOutput(), now = all.slice(at);
    at = all.length;
    return now;
}
function check(what, ok, got) {
    if (ok) return;
    failed++;
    console.error("FAIL: " + what + ", sent " + JSON.stringify(got));
}
var steps = [
    [function () {}, function (s) { check("the first frame", s.indexOf("first page") >= 0, s); }],
    [function () { ui.hidden = 0.3; }, function (s) { check("a hidden page changes: nothing", s === "", s); }],
    [function () { ui.hidden = 0.6; }, function (s) {
        check("again nothing", s === "", s);
        check("lastOutputString() is of that frame", ui.lastOutputString() === "", ui.lastOutputString());
    }],
    [function () { ui.shown = "two"; }, function (s) {
        check("a text changes: it, and the cursor back in the input", /two\x1b\[0m\x1b\[2;\d+H.*\x1b\[\?25h$/.test(s), s);
    }],
    [function () { ui.ttySendInput("\x1b[C"); }, function (s) {
        check("the cursor moves: only that", /^\x1b\[2;\d+H\x1b\[\d+ q\x1b\[\?25h$/.test(s), s);
    }],
    [function () { ui.hidden = 0.9; }, function (s) { check("and nothing again", s === "", s); }],
    [function () { ui.ttyResize(60, 20); }, function (s) { check("another size: all of it", s.indexOf("first page") >= 0, s); }]
];
(function next() {
    var step = steps.shift();
    if (!step) {
        print(failed ? failed + " failed" : "OK");
        return exit(failed ? 1 : 0);
    }
    step[0]();
    setTimeout(function () { step[1](sent()); next(); }, 60);
})();
