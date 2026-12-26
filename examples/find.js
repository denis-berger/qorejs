#!/usr/bin/env qorejs
// Recursive file finder — a mini `find <dir> -name <pattern>`.
// Showcases: QDir entryList with name filters and filter/sort flags,
//            QFileInfo isDir/isFile/absoluteFilePath, recursion.
//
//   qorejs examples/find.js                    # list all files under .
//   qorejs examples/find.js /etc "*.conf"      # find .conf files under /etc
//   qorejs examples/find.js /var/log "*.log"   # find .log files under /var/log
const root = argv[1] || ".";
const pattern = argv[2] || "*";

function find(path, pat, results) {
    var d = new QDir(path);
    if (!d.exists()) return;

    // Files matching the name filter
    var nameFilters = pat === "*" ? [] : [pat];
    var files = nameFilters.length
        ? d.entryList(nameFilters, QDir.Files | QDir.NoDotAndDotDot, QDir.Name)
        : d.entryList(QDir.Files | QDir.NoDotAndDotDot, QDir.Name);
    for (var i = 0; i < files.length; i++) {
        results.push(d.absoluteFilePath(files[i]));
    }

    // Recurse into subdirectories (no name filter — always walk all dirs), not into links
    // to one: a link to a folder above would never end.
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
