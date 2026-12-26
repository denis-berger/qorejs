#!/usr/bin/env qorejs
// The docs: links and their anchors, the files they name, no version in a QML import, and
// every example in examples/README.md (plans/030-global-review.md, R14-18, R14-19).
var ROOT = new QDir(__dirname + "/..").canonicalPath() + "/", failed = 0;

function fail(what) { failed++; console.error("FAIL: " + what); }
function read(path) {
    var f = new QFile(ROOT + path);
    if (!f.open(QIODevice.ReadOnly)) { fail("cannot read " + path); return ""; }
    var text = f.readAll().toString();
    f.close();
    return text;
}
function files(dir, pattern) {
    var d = new QDir(ROOT + dir), out = [];
    Array.from(d.entryList(pattern, QDir.Files, QDir.Name)).forEach(function (n) { out.push(dir + "/" + n); });
    Array.from(d.entryList(QDir.Dirs | QDir.NoDotAndDotDot, QDir.Name)).forEach(function (n) {
        out = out.concat(files(dir + "/" + n, pattern));
    });
    return out;
}
// Code blocks blanked: the lines keep their numbers.
function prose(text) {
    return text.replace(/^(```|~~~)[^]*?^\1/gm, function (block) { return block.replace(/[^\n]/g, ""); });
}
function lineOf(text, index) { return text.slice(0, index).split("\n").length; }

// As GitHub makes them from headings.
var anchorsOf = {};
function anchors(path) {
    if (anchorsOf[path]) return anchorsOf[path];
    var seen = {}, all = anchorsOf[path] = {};
    (prose(read(path)).match(/^#{1,6} .*$/gm) || []).forEach(function (h) {
        var id = h.replace(/^#+ +/, "").replace(/ *#*$/, "").replace(/\[([^\]]*)\]\([^)]*\)/g, "$1")
            .toLowerCase().replace(/[^\wÀ-ɏ\- ]/g, "").replace(/ /g, "-");
        var n = seen[id] || 0;
        seen[id] = n + 1;
        all[n ? id + "-" + n : id] = true;
    });
    return all;
}
function check(path) {
    var text = prose(read(path)), dir = path.replace(/[^\/]*$/, ""), m;
    for (var link = /\]\(([^)\s]+)\)/g; (m = link.exec(text));) {
        if (/^[a-z]+:/.test(m[1])) continue;
        var file = m[1].replace(/#.*$/, ""), anchor = m[1].slice(file.length + 1);
        var target = new QFileInfo(ROOT + (file ? dir + file : path)).canonicalFilePath().slice(ROOT.length);
        if (!target)
            fail(path + ":" + lineOf(text, m.index) + ": no file " + m[1]);
        else if (anchor && /\.md$/.test(target) && !anchors(target)[anchor])
            fail(path + ":" + lineOf(text, m.index) + ": no heading " + m[1]);
    }
    for (var named = /`((?:docs|lib|app|examples|tests|plans|scripts|packaging|cmake|buildroot)\/[\w\-.\/]+?\.\w+)`/g; (m = named.exec(text));)
        // "foo" and "widget" are the made-up names in the guides for new bindings.
        if (!/\b(foo|widget)\b/.test(m[1]) && !new QFileInfo(ROOT + m[1]).exists()
            && !new QFileInfo(ROOT + dir + m[1]).exists()) fail(path + ":" + lineOf(text, m.index) + ": no file " + m[1]);
}
["README.md", "CLAUDE.md", "examples/README.md"].concat(files("docs", ["*.md"]), files("lib", ["*.md"]), files("app", ["*.md"]))
    .forEach(check);

var readme = read("examples/README.md");
["examples", "examples/tui", "examples/wui"].forEach(function (dir) {
    Array.from(new QDir(ROOT + dir).entryList(["*.js", "*.mjs", "*.qml"], QDir.Files, QDir.Name)).forEach(function (n) {
        if (readme.indexOf(n) < 0) fail("examples/README.md does not name " + dir + "/" + n);
    });
});
["examples", "lib", "app", "tests"].forEach(function (dir) {
    files(dir, ["*.qml", "*.js"]).forEach(function (path) {
        var m = /^[^\/\n]*\bimport +(Qt\w+|Tui|TuiQml|Qore|Wui|Log|CliWeb)(\.\w+)* +\d+\.\d+/m.exec(read(path));
        if (m) fail(path + ": a version in '" + m[0].trim() + "'");
    });
});
console.log(failed ? failed + " failed" : "OK: docs");
exit(failed ? 1 : 0);
