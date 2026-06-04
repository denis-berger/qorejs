#!/usr/bin/env qorejs
// Recursive directory size — a mini `du -sh`.
// Showcases: QDir cd/cdUp, QFileInfo isDir/isFile/size, recursion.
//
//   qorejs examples/du.js          # current dir
//   qorejs examples/du.js /var/log
const root = argv[1] || ".";

function du(path) {
    let total = 0;
    const d = new QDir(path);
    const entries = d.entryList(QDir.AllEntries | QDir.NoDotAndDotDot, QDir.Name);

    for (let i = 0; i < entries.length; i++) {
        const name = entries[i];
        const fi = new QFileInfo(d.absoluteFilePath(name));
        if (fi.isSymLink()) continue;          // don't follow — avoid loops
        if (fi.isDir()) {
            total += du(fi.absoluteFilePath());
        } else if (fi.isFile()) {
            total += fi.size();
        }
    }
    return total;
}

const bytes = du(root);
const fi = new QFileInfo(root);
const label = fi.isDir() ? root : fi.fileName();

function humanSize(n) {
    if (n < 1024)        return n + " B";
    if (n < 1048576)     return (n / 1024).toFixed(1) + " KB";
    if (n < 1073741824)  return (n / 1048576).toFixed(1) + " MB";
    return (n / 1073741824).toFixed(1) + " GB";
}

console.log(humanSize(bytes) + "\t" + label);
exit(0);
