#!/usr/bin/env qorejs
// A small stat: mode, size, owner, times, where a link leads to.
//
//   qorejs examples/stat.js /tmp /etc/passwd
if (argv.length < 2) {
    console.error("usage: qorejs examples/stat.js <path> [path...]");
    exit(2);
}

function rwx(t) {
    return (t & 4 ? "r" : "-") + (t & 2 ? "w" : "-") + (t & 1 ? "x" : "-");
}
// ...Owner is what the file says, ...User what this process may do.
function mode(p) {
    return rwx((p >> 12) & 7) + rwx((p >> 4) & 7) + rwx(p & 7);
}
function showDate(label, dt) {
    console.log(label, isNaN(dt.getTime()) ? "(unavailable)" : dt.toISOString());
}

for (var i = 1; i < argv.length; i++) {
    var path = argv[i];
    var fi = new QFileInfo(path);
    if (!fi.exists() && !fi.isSymLink()) {
        console.error(path + ": not found");
        continue;
    }
    var type = fi.isSymLink() ? "l" : fi.isDir() ? "d" : "-";
    console.log("path:    ", fi.absoluteFilePath());
    console.log("type:    ", type + mode(fi.permissions()));
    console.log("size:    ", fi.size(), "bytes");
    console.log("owner:   ", fi.owner(), "(" + fi.ownerId() + ")");
    console.log("group:   ", fi.group(), "(" + fi.groupId() + ")");
    showDate("mtime:   ", fi.lastModified());
    showDate("atime:   ", fi.lastRead());
    showDate("btime:   ", fi.birthTime());
    if (fi.isSymLink()) console.log("link to: ", fi.symLinkTarget());
    if (i < argv.length - 1) console.log("");
}
exit(0);
