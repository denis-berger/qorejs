#!/usr/bin/env qorejs
// List a directory with file metadata — a mini `ls -l`.
// Showcases: QDir entryList with filters/sort, QFileInfo for metadata.
//
//   qorejs examples/ls.js          # list current dir
//   qorejs examples/ls.js /tmp     # list /tmp
const dirPath = argv[1] || ".";
const d = new QDir(dirPath);

if (!d.exists()) {
    console.error("no such directory:", dirPath);
    exit(1);
}

// Files only, sorted by name
const entries = d.entryList(QDir.Files | QDir.NoDotAndDotDot, QDir.Name);

console.log(d.absolutePath() + "/");
entries.forEach(function (name) {
    const fi = new QFileInfo(d.absoluteFilePath(name));
    const size = fi.size();
    const type = fi.isSymLink() ? "l" : fi.isDir() ? "d" : "-";
    const rx = fi.isReadable() ? "r" : "-";
    const wx = fi.isWritable() ? "w" : "-";
    const xx = fi.isExecutable() ? "x" : "-";
    console.log(`${type}${rx}${wx}${xx}  ${size.toString().padStart(10)}  ${name}`);
});

exit(0);
