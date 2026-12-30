#!/usr/bin/env qorejs
// Create (and optionally clean up) directory trees.
// Showcases: QDir mkdir/mkpath/rmdir/rmpath/exists/isEmpty/hasEntry,
//            QFileInfo isDir.
//
//   qorejs examples/mkdir.js             # demo: create + remove a temp tree
//   qorejs examples/mkdir.js /tmp/mydir  # create a directory tree
const target = argv[1] || "";

var tmp = "/tmp/qorejs-mkdir-demo-" + Math.random().toString(36).slice(2, 8);
var base = target || tmp;

var d = new QDir();

assert(d.mkpath(base + "/a/b/c"), "mkpath");
assert(new QFileInfo(base + "/a/b/c").isDir(), "isDir after mkpath");

assert(d.mkdir(base + "/x"), "mkdir");
assert(new QFileInfo(base + "/x").isDir(), "isDir after mkdir");

var xdir = new QDir(base + "/x");
assert(xdir.isEmpty(), "isEmpty on fresh dir");

// exists() has no argument: hasEntry() is for a name.
assert(d.hasEntry(base + "/a"), "hasEntry a");
assert(!d.hasEntry(base + "/nope"), "no hasEntry nope");

var f = new QFile(base + "/x/hello.txt");
f.open(QIODevice.WriteOnly);
f.write("hello");
f.close();
assert(!xdir.isEmpty(), "not empty after file");

// rmpath() removes it and the parents that are empty then. `base` still has x.
f.remove();
assert(d.rmpath(base + "/a/b/c"), "rmpath a/b/c");
assert(!d.hasEntry(base + "/a"), "a gone after rmpath");

assert(d.rmdir(base + "/x"), "rmdir x");

assert(d.rmdir(base), "rmdir base");

console.log("OK: mkdir demo passed");
exit(0);

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }
