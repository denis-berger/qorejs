#!/usr/bin/env qorejs
// LogView: messages of several lines, colors, and who reads further up stays there (review
// findings R12-9 and R12-12 to R12-14).
var t = require("./tui-cases.js"), check = t.check, drawn = "";
// Without the terminal, which the checks need.
var log = {};
["dbg", "inf", "wrn", "err"].forEach(function (level) {
    log[level] = function (text) { Log.muteChain(true); Log.get("n")[level](text); Log.muteChain(false); };
});
function texts() { return t.rows().map(r => r.replace(/ *[█▀▄|]?$/, "")); }
function nr(from, to) { var r = []; for (var i = from; i <= to; ++i) r.push("[INF] [n] " + i); return r; }

t.run([
    function () {
        log.err("an error"); log.wrn("a warning"); log.dbg("a detail"); log.inf("one\ntwo\nthree");
        t.screen("property alias v: v; property int ends: 0; Connections { target: v; function onAtYEndChanged() { s.ends++ } } LogView { id: v; categoryFilter: 'n'; focus: true; width: 40; height: 4 }", null, "import LogView");
    },
    function (s) {},
    function (s) {
        check("the last lines", texts(), ["[DBG] [n] a detail", "[INF] [n] one", "two", "three"]);
        check("records and lines", [s.v.count, s.v.contentHeight, s.v.scrollY, s.v.atYEnd], [4, 6, 2, true]);
        t.keys("\x1b[H");
    },
    function (s) {
        check("the first lines", texts().slice(0, 2), ["[ERR] [n] an error", "[WRN] [n] a warning"]);
        drawn = String(s.ttyCapturedOutput());
        // Black on a black terminal.
        check("colors", ["ERR", "WRN", "DBG"].map(l => (drawn.match("\\x1b\\[([0-9;]*)m\\[" + l) || [])[1])
                            .filter(c => !c || /(^|;)30(;|$)|38;2;0;0;/.test(c)), []);
        check("not at the end", s.v.atYEnd, false);
        s.ends = 0;
        log.inf("new");
    },
    function (s) {},
    function (s) {
        check("stays where it is", [s.v.scrollY, s.v.count, texts()[0]], [0, 5, "[ERR] [n] an error"]);
        t.keys("\x1b[F");
    },
    function (s) { log.inf("newer"); },
    function (s) {},
    function (s) {
        check("follows again", texts().slice(-2), ["[INF] [n] new", "[INF] [n] newer"]);
        check("told that it is at the end", s.ends, 1);
        s.v.height = 2;
    },
    function (s) {},
    function (s) {
        check("smaller", texts(), ["[INF] [n] new", "[INF] [n] newer"]);
        s.v.height = 5;
        for (var i = 0; i < 4100; ++i) log.inf(i);
    },
    function (s) {}, function (s) {},
    function (s) {
        check("the newest 4096", [s.v.count, s.v.contentHeight, s.v.rows[0].msg], [4096, 4096, "4"]);
        check("larger", texts(), nr(4095, 4099));
        s.v.scrollY = 1000;
        for (var i = 4100; i < 4110; ++i) log.inf(i);
    },
    function (s) {}, function (s) {},
    // The ten oldest are gone, the lines on the screen are the same.
    function (s) {
        check("reads on", [s.v.scrollY, texts()], [990, nr(1004, 1008)]);
        s.v.minLevel = "wrn";
    },
    function (s) {},
    function (s) {
        check("filter", s.v.count, 0);
        log.err("last");
    },
    function (s) {}, function (s) { check("filtered", texts()[0], "[ERR] [n] last"); }
]);
