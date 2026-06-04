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

// mkpath — create nested tree
assert(d.mkpath(base + "/a/b/c"), "mkpath");
assert(new QFileInfo(base + "/a/b/c").isDir(), "isDir after mkpath");

// mkdir — create single level
assert(d.mkdir(base + "/x"), "mkdir");
assert(new QFileInfo(base + "/x").isDir(), "isDir after mkdir");

// isEmpty on the empty dir
var xdir = new QDir(base + "/x");
assert(xdir.isEmpty(), "isEmpty on fresh dir");

// hasEntry checks (QDir.exists() is no-arg; use hasEntry for named lookup)
assert(d.hasEntry(base + "/a"), "hasEntry a");
assert(!d.hasEntry(base + "/nope"), "no hasEntry nope");

// Write a file into x so it's no longer empty
var f = new QFile(base + "/x/hello.txt");
f.open(QIODevice.WriteOnly);
f.write("hello");
f.close();
assert(!xdir.isEmpty(), "not empty after file");

// rmpath removes the leaf and all empty parents up to base
// (base still has /x so it survives)
f.remove();
assert(d.rmpath(base + "/a/b/c"), "rmpath a/b/c");
assert(!d.hasEntry(base + "/a"), "a gone after rmpath");

// rmdir — remove single dir
assert(d.rmdir(base + "/x"), "rmdir x");

// Final cleanup — remove the base dir
assert(d.rmdir(base), "rmdir base");

console.log("OK: mkdir demo passed");
exit(0);

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }
