#!/usr/bin/env qorejs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// 1. Info on a known file.
const fi = new QFileInfo("/etc/hostname");
assert(fi.exists(),                              "/etc/hostname exists");
assert(fi.isFile(),                              "isFile");
assert(!fi.isDir(),                              "not isDir");
assert(fi.fileName() === "hostname",             "fileName: " + fi.fileName());
assert(fi.absolutePath() === "/etc",             "absolutePath: " + fi.absolutePath());
assert(fi.absoluteFilePath() === "/etc/hostname","absoluteFilePath");
assert(fi.suffix() === "",                       "suffix empty: " + fi.suffix());
assert(fi.baseName() === "hostname",             "baseName: " + fi.baseName());
assert(fi.size() > 0,                            "size > 0: " + fi.size());
assert(fi.isReadable(),                          "readable");
assert(fi.isAbsolute(),                          "absolute path");
assert(!fi.isRelative(),                         "not relative");
assert(!fi.isSymLink(),                          "not symlink");

// 2. Info on a directory.
const di = new QFileInfo("/tmp");
assert(di.exists(),           "/tmp exists");
assert(di.isDir(),            "isDir");
assert(!di.isFile(),          "not isFile");
assert(di.fileName() === "tmp","dir fileName: " + di.fileName());
assert(di.isReadable(),       "dir readable");
assert(di.isWritable(),       "dir writable");

// 3. Extension parsing with compound suffix.
const fi2 = new QFileInfo("/path/to/archive.tar.gz");
assert(fi2.suffix()         === "gz",        "suffix: " + fi2.suffix());
assert(fi2.completeSuffix() === "tar.gz",    "completeSuffix: " + fi2.completeSuffix());
assert(fi2.baseName()       === "archive",   "baseName: " + fi2.baseName());
assert(fi2.fileName()       === "archive.tar.gz", "fileName: " + fi2.fileName());
assert(fi2.path()           === "/path/to",  "path: " + fi2.path());

// 4. setFile() retargets the object.
const fi3 = new QFileInfo("/etc/hostname");
fi3.setFile("/etc/passwd");
assert(fi3.fileName() === "passwd", "setFile/fileName: " + fi3.fileName());
assert(fi3.exists(),                "setFile target exists");

// 5. Nonexistent path returns sensible falsy values.
const fi4 = new QFileInfo("/no/such/file/" + Date.now());
assert(!fi4.exists(),    "nonexistent: exists() false");
assert(!fi4.isFile(),    "nonexistent: isFile false");
assert(!fi4.isDir(),     "nonexistent: isDir false");
assert(!fi4.isReadable(),"nonexistent: isReadable false");

// 6. canonicalFilePath() resolves symlinks; returns empty for nonexistent.
const canon = new QFileInfo("/tmp");
assert(canon.canonicalFilePath().length > 0, "canonicalFilePath non-empty for /tmp");

// 7. Timestamps cross the V4 boundary as JS Date objects.
const ts = new QFileInfo("/etc/hostname");
const m = ts.lastModified();
assert(m instanceof Date,                 "lastModified is Date");
assert(!isNaN(m.getTime()),               "lastModified valid epoch");
assert(ts.lastRead()  instanceof Date,    "lastRead is Date");
assert(ts.birthTime() instanceof Date,    "birthTime is Date");

// 8. Ownership and permissions exposed.
const own = new QFileInfo("/etc/hostname");
assert(typeof own.owner() === "string" && own.owner().length > 0, "owner string");
assert(typeof own.group() === "string" && own.group().length > 0, "group string");
assert(typeof own.ownerId() === "number" && own.ownerId() >= 0,   "ownerId number");
assert(typeof own.groupId() === "number" && own.groupId() >= 0,   "groupId number");
assert(typeof own.permissions() === "number" && own.permissions() > 0, "permissions int");

// 9. symLinkTarget round-trips through /tmp.
const linkPath = "/tmp/qorejs-fi-symtest-" + Date.now();
const lp = new QProcess();
lp.start("/bin/ln", ["-s", "/etc/hostname", linkPath]);
lp.waitForFinished(2000);
const link = new QFileInfo(linkPath);
assert(link.isSymLink(),                                    "isSymLink");
assert(link.symLinkTarget() === "/etc/hostname",            "symLinkTarget: " + link.symLinkTarget());
new QFile(linkPath).remove();

console.log("OK: qfileinfo");
exit(0);
