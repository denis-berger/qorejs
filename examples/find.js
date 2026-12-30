#!/usr/bin/env qorejs
// A small find:
//
//   qorejs examples/find.js                    # all files below .
//   qorejs examples/find.js /etc "*.conf"
const root = argv[1] || ".";
const pattern = argv[2] || "*";

function find(path, pat, results) {
    var d = new QDir(path);
    if (!d.exists()) return;

    var nameFilters = pat === "*" ? [] : [pat];
    var files = nameFilters.length
        ? d.entryList(nameFilters, QDir.Files | QDir.NoDotAndDotDot, QDir.Name)
        : d.entryList(QDir.Files | QDir.NoDotAndDotDot, QDir.Name);
    for (var i = 0; i < files.length; i++) {
        results.push(d.absoluteFilePath(files[i]));
    }

    // All folders, whatever their name; not a link to one, which may lead to a folder above.
    var dirs = d.entryList(QDir.Dirs | QDir.NoDotAndDotDot | QDir.NoSymLinks, QDir.Name);
    for (var j = 0; j < dirs.length; j++) {
        find(d.absoluteFilePath(dirs[j]), pat, results);
    }
}

var results = [];
find(root, pattern, results);
results.forEach(function (p) { console.log(p); });
console.log(results.length + " files");
exit(0);
