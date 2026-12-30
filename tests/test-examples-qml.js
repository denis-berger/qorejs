#!/usr/bin/env qorejs
// Every QML example, headless for a second: it has to load, run without a warning, and
// either go on running or end with 0. (plans/030-global-review.md, R14-13)
var ROOT = new QDir(__dirname + "/../examples").canonicalPath(), SECOND = 1000, AT_ONCE = 8;
// Not a program by itself, or in need of hardware, of a device to connect to, or of
// a shared state (test-wui-tickets.sh, test-wui-examples.sh).
var LEAVE_OUT = /\/[A-Z][^\/]*\.qml$|\/(device|local|poll|settings|thermostat|tickets)\/|\/(bluetooth-|rtt-)|\/(remote-screen-client|device-app)\.qml$/;

var files = [];
(function list(dir) {
    var d = new QDir(dir);
    Array.from(d.entryList(["*.qml"], QDir.Files, QDir.Name)).forEach(function (f) { files.push(dir + "/" + f); });
    Array.from(d.entryList(QDir.Dirs | QDir.NoDotAndDotDot, QDir.Name)).forEach(function (f) { list(dir + "/" + f); });
})(ROOT);
files = files.filter(function (f) { return !LEAVE_OUT.test(f.slice(ROOT.length)); });

function read(path) {
    var f = new QFile(path);
    f.open(QIODevice.ReadOnly);
    var text = f.readAll().toString();
    f.close();
    return text;
}
function missingPlugin(file) {
    var used = read(file).match(/^import Qore\.\w+/gm) || [], here = new QFileInfo("/proc/self/exe").canonicalFilePath();
    if (/cli-admin\.qml$/.test(file)) used.push("import Qore.Sql");     // admin-tree.js
    return used.map(function (u) { return u.slice(12); }).find(function (name) {
        return !new QFileInfo(here.replace(/[^\/]*$/, "qml/Qore/" + name)).exists();
    });
}

var home = new QTemporaryDir(), failed = 0, running = 0, done = 0;
Sys.setenv("QOREJS_TTY", "buffer");
Sys.setenv("HOME", home.path());
// A QProcess does not keep this one alive: without it the end comes, with 0, when all that run are
// asked to stop at once.
setInterval(function () {}, SECOND);

function next() {
    while (running < AT_ONCE && files.length) start(files.shift());
    if (running) return;
    console.log(failed ? failed + " failed" : "OK: " + done + " QML examples");
    exit(failed ? 1 : 0);
}
function start(file) {
    var name = file.slice(ROOT.length + 1), missing = missingPlugin(file);
    if (missing) { console.log("SKIP: " + name + ": no Qore." + missing); return; }
    var p = new QProcess(), stopped = false;
    var timer = setTimeout(function () { stopped = true; p.terminate(); }, SECOND);
    running++;
    p.setStandardInputFile("/dev/null");
    p.finished.connect(function (code) {
        clearTimeout(timer);
        var said = p.readAllStandardError().toString().trim();
        if (said || (!stopped && code !== 0)) {
            failed++;
            console.error("FAIL: " + name + ": exit code " + code + "\n" + said);
        }
        running--;
        done++;
        next();
    });
    p.start("/proc/self/exe", [file]);
}
next();
