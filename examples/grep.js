#!/usr/bin/env qorejs
// A small grep, with QCommandLineParser, QRegularExpression, QFile and QDir.
//
//   qorejs examples/grep.js [-i] [-v] [-r] [-e EXT,...] PATTERN [PATH]
//   qorejs examples/grep.js -i "todo|fixme" .
//   qorejs examples/grep.js --help
//
// Exits with 0 if there was a match, else with 1.

function main() {
    var p = new QCommandLineParser();
    p.setApplicationDescription("Search files for a regex pattern.");
    p.addHelpOption();
    p.addOption(new QCommandLineOption(["i", "ignore-case"], "case-insensitive match"));
    p.addOption(new QCommandLineOption(["v", "invert"], "invert: print non-matching lines"));
    p.addOption(new QCommandLineOption(["r", "recursive"], "descend into subdirectories"));
    p.addOption(new QCommandLineOption(["e", "ext"],
        "comma-separated extensions to search", "ext",
        "js,qml,cpp,h,txt,json,sh,md"));
    p.addPositionalArgument("pattern", "regex to search for");
    p.addPositionalArgument("path", "file or directory (default: .)");
    // True after --help or a mistake. exit() ends the process only later, so return.
    if (p.process(argv)) return;

    var pos = p.positionalArguments();
    if (pos.length < 1) {
        console.error("grep: PATTERN is required (see --help)");
        exit(1);
        return;
    }
    var pattern    = pos[0];
    var searchPath = pos.length > 1 ? pos[1] : ".";
    var ignoreCase = p.isSet("ignore-case");
    var invert     = p.isSet("invert");
    var recursive  = p.isSet("recursive");

    var re = new QRegularExpression(
        pattern,
        ignoreCase ? QRegularExpression.CaseInsensitiveOption
                   : QRegularExpression.NoPatternOption);
    if (!re.isValid()) {
        console.error("grep: bad regex:", re.errorString());
        exit(1);
        return;
    }

    var exts = p.value("ext").split(",").map(function (e) { return "*." + e; });
    var matches = 0;

    function grepFile(filePath) {
        var f = new QFile(filePath);
        if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) return;
        var lineNum = 0;
        while (true) {
            var line = f.readLine().toString();
            if (line.length === 0) break;
            lineNum++;
            if (re.match(line) !== invert) {
                console.log(filePath + ":" + lineNum + ": " + line.trim());
                matches++;
            }
        }
        f.close();
    }

    function collectFiles(dirPath, out) {
        var d = new QDir(dirPath);
        var files = d.entryList(exts, QDir.Files | QDir.NoDotAndDotDot, QDir.Name);
        for (var i = 0; i < files.length; i++) out.push(d.absoluteFilePath(files[i]));
        if (!recursive) return;
        var subs = d.entryList([], QDir.Dirs | QDir.NoDotAndDotDot, QDir.Name);
        for (var j = 0; j < subs.length; j++) collectFiles(d.absoluteFilePath(subs[j]), out);
    }

    var fi = new QFileInfo(searchPath);
    if (fi.isFile()) {
        grepFile(searchPath);
    } else if (fi.isDir()) {
        var files = [];
        collectFiles(searchPath, files);
        for (var k = 0; k < files.length; k++) grepFile(files[k]);
    } else {
        console.error("grep: not a file or directory:", searchPath);
        exit(1);
        return;
    }

    console.log(matches + " match" + (matches === 1 ? "" : "es"));
    exit(matches > 0 ? 0 : 1);
}

main();
