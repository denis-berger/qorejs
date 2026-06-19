#!/usr/bin/env qorejs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// 1. Path queries on a known directory.
const tmp = new QDir("/tmp");
assert(tmp.exists(),                          "/tmp exists");
assert(tmp.absolutePath() === "/tmp",         "absolutePath: " + tmp.absolutePath());
assert(tmp.dirName() === "tmp",               "dirName: " + tmp.dirName());
assert(tmp.isAbsolute(),                      "isAbsolute");
assert(!tmp.isRelative(),                     "not isRelative");
assert(tmp.isReadable(),                      "isReadable");
assert(tmp.filePath("x") === "tmp/x" || tmp.filePath("x").endsWith("/x"), "filePath");
assert(tmp.absoluteFilePath("x") === "/tmp/x","absoluteFilePath");

// 2. Non-existent directory.
const nodir = new QDir("/no/such/dir/" + Date.now());
assert(!nodir.exists(), "nonexistent dir: exists() false");

// 3. mkdir + hasEntry + rmdir round-trip.
const name3 = "qorejs-qdir-" + Date.now();
assert(tmp.mkdir(name3),             "mkdir");
assert(tmp.hasEntry(name3),          "hasEntry after mkdir");
assert(tmp.rmdir(name3),             "rmdir");
assert(!tmp.hasEntry(name3),         "hasEntry false after rmdir");

// 4. mkpath + rmpath for nested paths.
const name4 = "qorejs-qdir-" + Date.now();
const nested = name4 + "/a/b/c";
assert(tmp.mkpath(nested),           "mkpath nested");
assert(tmp.hasEntry(name4),          "top-level dir created by mkpath");
assert(tmp.rmpath(nested),           "rmpath deepest leaf");
// rmpath removes the entire chain if all dirs are empty
assert(!new QDir("/tmp/" + nested).exists(), "nested dir gone after rmpath");

// 5. cd + cdUp navigation.
const name5 = "qorejs-qdir-" + Date.now();
tmp.mkdir(name5);
const nav = new QDir("/tmp");
assert(nav.cd(name5),                "cd into subdir");
assert(nav.dirName() === name5,      "dirName after cd: " + nav.dirName());
assert(nav.cdUp(),                   "cdUp");
assert(nav.dirName() === "tmp",      "dirName after cdUp: " + nav.dirName());
tmp.rmdir(name5);

// 6. setPath changes the pointed-at directory.
const d6 = new QDir("/tmp");
d6.setPath("/var");
assert(d6.path() === "/var",          "setPath: " + d6.path());
assert(d6.absolutePath() === "/var",  "absolutePath after setPath");

// 7. entryList returns a JS Array; NoDotAndDotDot excludes . and ..
const entries = new QDir("/tmp").entryList(QDir.AllEntries | QDir.NoDotAndDotDot);
assert(typeof entries === "object" && typeof entries.length === "number", "entryList returns array-like");
assert(entries.indexOf(".") === -1,    "NoDotAndDotDot: no '.'");
assert(entries.indexOf("..") === -1,   "NoDotAndDotDot: no '..'");

// entryList with nameFilters returns only matching names.
const name7 = "qorejs-qdir-" + Date.now();
tmp.mkdir(name7);
const sub7 = new QDir("/tmp/" + name7);
const qf1 = new QFile("/tmp/" + name7 + "/a.txt");
const qf2 = new QFile("/tmp/" + name7 + "/b.log");
qf1.open(QIODevice.WriteOnly); qf1.close();
qf2.open(QIODevice.WriteOnly); qf2.close();
const txts = sub7.entryList(["*.txt"], QDir.Files);
assert(txts.length === 1 && txts[0] === "a.txt", "nameFilter *.txt: " + txts);
const all = sub7.entryList(QDir.Files);
assert(all.length === 2, "all files: " + all.length);
sub7.remove("a.txt");
sub7.remove("b.log");
tmp.rmdir(name7);

// 8. remove() deletes a file relative to the dir; rename() renames one.
const name8 = "qorejs-qdir-" + Date.now();
tmp.mkdir(name8);
const sub8 = new QDir("/tmp/" + name8);
const qf = new QFile("/tmp/" + name8 + "/orig.txt");
qf.open(QIODevice.WriteOnly); qf.close();
assert(sub8.hasEntry("orig.txt"),    "orig.txt created");
assert(sub8.rename("orig.txt", "renamed.txt"), "rename");
assert(!sub8.hasEntry("orig.txt"),   "orig gone after rename");
assert(sub8.hasEntry("renamed.txt"), "renamed.txt exists");
assert(sub8.remove("renamed.txt"),   "remove file via QDir");
assert(!sub8.hasEntry("renamed.txt"),"gone after remove");
tmp.rmdir(name8);

// 9. Enum values accessible and composable.
assert(QDir.Files    > 0,  "QDir.Files");
assert(QDir.Dirs     > 0,  "QDir.Dirs");
assert(QDir.AllEntries > 0,"QDir.AllEntries");
assert(QDir.NoDotAndDotDot > 0, "QDir.NoDotAndDotDot");
assert(typeof QDir.NoFilter === "number", "QDir.NoFilter is number");
assert(typeof QDir.NoSort   === "number", "QDir.NoSort is number");
assert(QDir.Name >= 0,     "QDir.Name");
assert(QDir.DirsFirst > 0, "QDir.DirsFirst");

console.log("OK: qdir");
exit(0);
