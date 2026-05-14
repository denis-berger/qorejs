#!/usr/bin/env dosjs
// Mini grep — search files for a regex pattern.
// Showcases: QRegularExpression match/capture, QFile line-by-line reading,
//            QDir entryList, QFileInfo.
//
//   dosjs examples/grep.js pattern [file_or_dir]
//   dosjs examples/grep.js "TODO|FIXME" .
if (argv.length < 2) {
    console.error("usage: dosjs examples/grep.js <pattern> [path]");
    exit(1);
}
var pattern = argv[1];
var searchPath = argv[2] || ".";

var re = new QRegularExpression(pattern);
if (!re.isValid()) {
    console.error("bad regex:", re.errorString());
    exit(1);
}

var matches = 0;

function grepFile(filePath) {
    var f = new QFile(filePath);
    if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) return;

    var lineNum = 0;
    while (true) {
        var line = f.readLine().toString();
        if (line.length === 0) break;
        lineNum++;
        if (re.match(line)) {
            var cap = re.capture(line);
            console.log(filePath + ":" + lineNum + ": " + line.trim());
            matches++;
        }
    }
    f.close();
}

// If path is a file, grep it directly
var fi = new QFileInfo(searchPath);
if (fi.isFile()) {
    grepFile(searchPath);
} else if (fi.isDir()) {
    // Walk directory for .js, .qml, .cpp, .h, .txt, .json, .sh files
    var d = new QDir(searchPath);
    var files = d.entryList(
        ["*.js", "*.qml", "*.cpp", "*.h", "*.txt", "*.json", "*.sh", "*.md"],
        QDir.Files | QDir.NoDotAndDotDot,
        QDir.Name
    );
    for (var i = 0; i < files.length; i++) {
        grepFile(d.absoluteFilePath(files[i]));
    }
}

console.log(matches + " match" + (matches === 1 ? "" : "es"));
exit(matches > 0 ? 0 : 1);
