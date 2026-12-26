#!/usr/bin/env qorejs
// Fs.list(), glob() and walk() show all that is there, and copyTree() makes the same again
// (review findings R12-17 to R12-19).
var failed = 0;
function check(what, got, want) {
    got = JSON.stringify(got); want = JSON.stringify(want);
    if (got !== want) { ++failed; console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want); }
}
var dir = new QTemporaryDir(), top = dir.path();
if (!dir.isValid() || !top) throw new Error("no temporary directory");
function touch(path) { var f = new QFile(path); if (!f.open(QIODevice.WriteOnly)) throw new Error(path); f.close(); }
function sh(command) {
    var p = new QProcess();
    p.setWorkingDirectory(top);
    p.start("sh", ["-c", command]);
    if (!p.waitForFinished(5000) || p.exitCode() !== 0) throw new Error(command);
    return String(p.readAllStandardOutput()).trim();
}
function short(paths) { return paths.map(p => p.replace(top + "/", "")); }

Fs.mkpath(top + "/src/sub"); Fs.mkpath(top + "/src/private");
["src/a.conf", "src/B.CONF", "src/sub/n", "src/private/p"].forEach(p => touch(top + "/" + p));
sh("ln -s nowhere src/broken; ln -s . src/loop1; ln -s . src/loop2; ln -s sub src/tosub; mkfifo src/pipe; chmod 700 src/private; ln -s src link");

check("list", Fs.list(top + "/src").sort(),
      ["B.CONF", "a.conf", "broken", "loop1", "loop2", "pipe", "private", "sub", "tosub"]);
check("glob", short(Fs.glob(top + "/src/*.conf")), ["src/a.conf"]);
check("list with a pattern", Fs.list(top + "/src", ["*.CONF"]), ["B.CONF"]);
check("walk with a pattern", short(Fs.walk(top + "/src", ["*.conf"])), ["src/a.conf"]);
check("a device", Fs.glob("/dev/nul?"), ["/dev/null"]);
check("walk", short(Fs.walk(top + "/src")),
      ["src/B.CONF", "src/a.conf", "src/broken", "src/pipe", "src/private/p", "src/sub/n"]);

// Into itself, by any way. Nothing is made for it.
check("into itself", ["/src", "/src/x/y", "/link/x", "/src/../src/x"].map(p => Fs.copyTree(top + "/src", top + p)),
      [false, false, false, false]);
check("nothing there from that", new QFileInfo(top + "/src/x").exists(), false);
check("empty paths", [Fs.copyTree("", top + "/z"), Fs.copyTree(top + "/src", ""), Fs.copyTree(top + "/src/a.conf", top + "/z")],
      [false, false, false]);

// The pipe cannot be copied, which is told; the rest is there.
check("with a pipe", Fs.copyTree(top + "/src", top + "/new/copy"), false);
sh("rm src/pipe");
check("without", Fs.copyTree(top + "/src", top + "/copy"), true);
["/new/copy", "/copy"].forEach(function (c) {
    check(c, Fs.list(top + c).sort(), ["B.CONF", "a.conf", "broken", "loop1", "loop2", "private", "sub", "tosub"]);
    check(c + ": links", sh("readlink ." + c + "/broken ." + c + "/loop1 ." + c + "/tosub").split("\n"), ["nowhere", ".", "sub"]);
    check(c + ": permissions", sh("stat -c %a ." + c + "/private"), "700");
});
check("a name that begins the same", Fs.copyTree(top + "/src/sub", top + "/src/sub2"), true);
check("a file that is there", Fs.copyTree(top + "/src/sub", top + "/src/sub2"), false);
if (!failed) print("OK");
exit(failed ? 1 : 0);
