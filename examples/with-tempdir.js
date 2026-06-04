#!/usr/bin/env qorejs
// Create a temporary directory, populate it, list its contents,
// then auto-clean up when the QTemporaryDir goes out of scope.

var tmp = new QTemporaryDir();
if (!tmp.isValid()) {
    console.error("Failed to create temp dir:", tmp.errorString());
    exit(1);
}
console.log("Temp dir:", tmp.path());

// Write a couple of files.
var names = ["alpha.txt", "beta.txt", "gamma.txt"];
for (var i = 0; i < names.length; i++) {
    var f = new QFile(tmp.filePath(names[i]));
    f.open(QIODevice.WriteOnly);
    var ts = new QTextStream(f);
    ts.write("Content of " + names[i] + "\n");
    ts.flush();
    f.close();
}

// List the temp dir.
var d = new QDir(tmp.path());
var entries = d.entryList(QDir.Files, QDir.Name);
console.log("Files (" + entries.length + "):");
for (var j = 0; j < entries.length; j++)
    console.log("  " + entries[j]);

// Explicit cleanup (also happens automatically on JS GC).
tmp.remove();
console.log("Cleaned up.");
exit(0);
