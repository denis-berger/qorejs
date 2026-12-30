#!/usr/bin/env qorejs
// Fs.removeTree() removes what it is asked for and nothing else (review finding R12-1): an
// empty path, or an undefined, was the working directory, and a link to a directory
// emptied that directory.
var failed = 0;
function check(what, got, want) {
    got = JSON.stringify(got); want = JSON.stringify(want);
    if (got !== want) { ++failed; console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want); }
}
var dir = new QTemporaryDir(), top = dir.path();
if (!dir.isValid() || !top) throw new Error("no temporary directory");
function touch(path) { var f = new QFile(path); if (!f.open(QIODevice.WriteOnly)) throw new Error(path); f.close(); }
function ln(target, path) {
    var p = new QProcess();
    p.start("ln", ["-s", target, path]);
    if (!p.waitForFinished(5000) || p.exitCode() !== 0) throw new Error(path);
}

Fs.mkpath(top + "/work/sub"); Fs.mkpath(top + "/other"); touch(top + "/work/sub/a"); touch(top + "/work/b"); touch(top + "/other/keep");
ln(top + "/other", top + "/work/link");
var before = Sys.cwd();
// Nothing below may run anywhere else. A throw stops the script, exit() does not.
if (!Sys.chdir(top + "/work") || Sys.cwd() !== new QFileInfo(top + "/work").canonicalFilePath())
    throw new Error("not in the temporary directory");

var missing;
// With Qt 6.12 the last two are the names "undefined" and "null", which are not there (quirk #40).
var noName = new QFile("x"); noName.setFileName(null);
var named = noName.fileName() === "null";
check("nothing", [Fs.removeTree(""), Fs.removeTree(missing), Fs.removeTree(null)], [false, named, named]);
check("the working directory", Fs.list(top + "/work"), ["b", "link", "sub"]);
check("a link", [Fs.removeTree("link"), Fs.removeTree("link/"), Fs.removeTree(top + "/work/link//")], [false, false, false]);
check("where it points to", Fs.list(top + "/other"), ["keep"]);
check("a file", [Fs.removeTree("b"), Fs.list(".")], [false, ["b", "link", "sub"]]);
check("what is not there", Fs.removeTree("no"), true);
check("a directory", [Fs.removeTree("sub/"), Fs.list(".")], [true, ["b", "link"]]);
Sys.chdir(before);
check("with a link in it", [Fs.removeTree(top + "/work"), Fs.list(top), Fs.list(top + "/other")], [true, ["other"], ["keep"]]);
if (!failed) print("OK");
exit(failed ? 1 : 0);
