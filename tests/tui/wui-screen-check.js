// requires: httpserver
// A Tui Screen served by --serve-web, used by browsers that are not real ones. Driven by
// test-wui-screen.sh, which owns the server.
//
//   qorejs wui-screen-check.js <part> <host:port>
var tabs = require('./fake-tab.js').on(argv[2]), Tab = tabs.Tab, until = tabs.until;
var Wui = require('../../lib/web/wui.js');

setTimeout(function () { print("FAIL timeout"); exit(1); }, 30000);
function pass(msg) { print("PASS " + msg); }

// The terminal of a page, in place of lib/wui/web/terminal.js: what was sent to it, without
// the colors and moves, and a way to type. One tab is opened after the other, so the terminal
// that appears belongs to the newest.
var newest = null;
Wui.hook("qore.terminal", {
    mounted: function () { this.owner = newest; newest.terminal = this; this.emit("_opened", { cols: 100, rows: 30 }); },
    received: function (name, data) { if (name === "out") this.owner.output += data; }
});
function open(user) {
    var tab = newest = new Tab(user, "/");
    tab.output = ""; tab.terminal = null; tab.said = [];
    tab.app.on("status", function (s) { tab.said.push(s); });
    tab.shows = function (text) {
        function shown() { return tab.output.replace(/\x1b\[[0-9;:?]*[ -\/]*[@-~]/g, ""); }
        return until(user + " sees " + text, function () { return shown().indexOf(text) >= 0; })
        .catch(function (e) { throw new Error(e.message + " in: " + shown()); });
    };
    tab.type = function (keys) { tab.output = ""; tab.terminal.emit("_typed", keys); };
    // Over, and it stays so: a tab that connects again would start it again.
    tab.ends = function () {
        return until(user + "'s has ended, not " + tab.app.status, function () { return tab.app.status === "ended"; })
        .then(function () { return new Promise(function (r) { setTimeout(r, 1200); }); })
        .then(function () { if (tab.app.status !== "ended") throw new Error(user + ": " + tab.said.join(", ")); });
    };
    return until(user + " has a terminal", function () { return tab.terminal; }).then(function () { return tab; });
}

var parts = {
    dashboard: function () {
        var ada;
        return open("ada").then(function (tab) { ada = tab; return ada.shows(QSysInfo.kernelVersion()); })
        .then(function () { ada.type("q"); return ada.ends(); })
        .then(function () { pass("a screen made for --serve, and its signal done"); });
    },

    ends: function () {
        var ada, ben, cleo;
        return open("ada").then(function (tab) { ada = tab; return open("ben"); })
        .then(function (tab) { ben = tab; return open("cleo"); })
        .then(function (tab) {
            cleo = tab;
            return Promise.all([ada.shows("for ada, a file beside it, 0 keys"), ada.shows("100 columns"), ben.shows("for ben"), cleo.shows("for cleo")]);
        })
        .then(function () { pass("who looks at it, a file beside it, the size"); ada.type("abc"); return ada.shows("3"); })
        .then(function () { ben.type("q"); ada.type("d"); return Promise.all([ben.ends(), ada.shows("4")]); })
        .then(function () { cleo.type("x"); return cleo.ends(); })
        .then(function () { pass("Qt.quit() and Qt.exit() end the one session"); ada.type("e"); return ada.shows("5"); })
        .then(function () { ada.type("\x03"); return ada.ends(); })
        .then(function () { return open("ada"); })
        .then(function (tab) { return tab.shows("0 keys"); })
        .then(function () { pass("Ctrl+C does, too; a new page starts it again"); });
    },

    shared: function () {
        var ada, ben;
        return open("ada").then(function (tab) { ada = tab; return open("ben"); })
        .then(function (tab) { ben = tab; return Promise.all([ada.shows("21.0°"), ben.shows("21.0°")]); })
        .then(function () { ben.output = ""; ada.type("+"); return Promise.all([ada.shows("5"), ben.shows("5")]); })
        .then(function () { pass("two screens on one shared state"); });
    },

    atonce: function () {
        var tab = newest = new Tab("ada", "/");
        tab.output = "";
        return until("ended, not " + tab.app.status, function () { return tab.app.status === "ended"; })
        .then(function () { pass("a screen that quits while it starts"); });
    },

    broken: function () {
        var tab = newest = new Tab("ada", "/");
        return until("closed, not " + tab.app.status, function () { return tab.app.status === "closed"; })
        .then(function () { pass("a screen that cannot be made"); });
    }
};

parts[argv[1]]().then(function () { print("SCREEN OK"); exit(0); }).catch(function (e) { print("FAIL " + e.message); exit(1); });
