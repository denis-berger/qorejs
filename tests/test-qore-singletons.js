#!/usr/bin/env qorejs
// Host-portable Qore singletons (Sys / Crypto / Bytes) aliased to bare JS
// globals by the qorejs host. The same singletons are reachable via
// `import Qore` from any QML host — see tests/test-qore-singletons.qml.
var t = require("../lib/test");

t.run("Sys: process info", function () {
    t.equal(typeof Sys.pid, "number", "pid is a number");
    t.ok(Sys.pid > 0, "pid positive");
    t.equal(typeof Sys.cwd(), "string", "cwd is a string");
    t.ok(Sys.cwd().length > 0, "cwd non-empty");
    t.equal(typeof Sys.hostname(), "string", "hostname is a string");
});

t.run("Sys: environment", function () {
    Sys.setenv("QOREJS_TEST_VAR", "value42");
    t.equal(Sys.getenv("QOREJS_TEST_VAR"), "value42", "getenv reads what setenv wrote");
    t.equal(Sys.getenv("QOREJS_NO_SUCH_VAR", "fallback"), "fallback", "default on missing");
    Sys.setenv("QOREJS_EMPTY_VAR", "");
    t.equal(Sys.getenv("QOREJS_EMPTY_VAR", "fallback"), "", "set-but-empty beats default");
    t.ok(Sys.unsetenv("QOREJS_TEST_VAR"), "unsetenv returns true");
    t.equal(Sys.getenv("QOREJS_TEST_VAR", "gone"), "gone", "var cleared after unsetenv");
    var env = Sys.env();
    t.equal(typeof env.PATH, "string", "env() snapshot has PATH");
});

t.run("Sys: which", function () {
    t.ok(Sys.which("sh").length > 0, "which finds sh");
    t.equal(Sys.which("definitely-not-a-real-binary-xyz"), "", "missing -> empty string");
});

t.run("Crypto: uuid", function () {
    var u = Crypto.randomUUID();
    t.equal(u.length, 36, "uuid is 36 chars (no braces)");
    t.match(u, /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/,
            "uuid is RFC4122 v4");
    t.notEqual(Crypto.randomUUID(), u, "successive uuids differ");
});

t.run("Crypto: random ints + bytes", function () {
    for (var i = 0; i < 50; i++) {
        var n = Crypto.randomInt(10);
        t.ok(n >= 0 && n < 10, "randomInt(10) in [0,10)");
        var m = Crypto.randomInt(100, 110);
        t.ok(m >= 100 && m < 110, "randomInt(100,110) in range");
    }
    t.equal(Crypto.randomInt(5, 5), 5, "empty range returns lo");
    t.equal(Crypto.randomBytes(16).byteLength, 16, "randomBytes length");
    t.equal(Crypto.randomBytes(0).byteLength, 0, "randomBytes(0) empty");
    var d = Crypto.randomDouble();
    t.ok(d >= 0 && d < 1, "randomDouble in [0,1)");
});

t.run("Bytes: base64 / hex round-trips", function () {
    var b64 = Bytes.toBase64("hello");
    t.equal(b64, "aGVsbG8=", "toBase64(hello)");
    t.equal(Bytes.fromBase64(b64).toString(), "hello", "fromBase64 round-trips");
    t.equal(Bytes.toHex("AB"), "4142", "toHex(AB)");
    t.equal(Bytes.fromHex("4142").toString(), "AB", "fromHex round-trips");
});

t.run("Bytes: compress round-trip", function () {
    var data = "the quick brown fox jumps over the lazy dog ".repeat(8);
    var packed = Bytes.compress(data);
    t.ok(packed.byteLength < data.length, "compressed smaller than input");
    t.equal(Bytes.uncompress(packed).toString(), data, "uncompress round-trips");
});

t.run("Fs: list / walk / glob", function () {
    // Anchor to this test file's own directory so the result is independent of
    // cwd (the runner chdirs into tests/). __dirname is the tests/ dir.
    var dir = __dirname;

    var names = Fs.list(dir);
    t.ok(names.length > 0, "list returns entries");
    t.notEqual(names.indexOf("test-qore-singletons.js"), -1, "list finds this test by name");
    t.equal(names.indexOf("."), -1, "list excludes .");
    t.equal(names.indexOf(".."), -1, "list excludes ..");

    var js = Fs.list(dir, ["*.js"]);
    t.ok(js.length >= 1, "list with filter returns .js files");
    t.notEqual(js.indexOf("test-qore-singletons.js"), -1, "filtered list has this test");
    t.equal(js.indexOf("test-qore-singletons.qml"), -1, "filtered list excludes .qml");

    t.equal(Fs.list("/no/such/dir").length, 0, "list of missing dir is empty");

    // tests/ has subdirs (tui/, fixtures/) — walk must recurse into them.
    var sh = Fs.walk(dir, ["*.sh"]);
    t.ok(sh.length > 0, "walk recurses into subdirs to find .sh files");
    t.match(sh[0], /\.sh$/, "walk returns full paths");
    t.ok(sh.some(function (p) { return p.indexOf("/tui/") !== -1; }),
         "walk descended into tui/ subdir");
    t.equal(Fs.walk("/no/such/dir").length, 0, "walk of missing dir is empty");

    var globbed = Fs.glob(dir + "/test-qore-singletons.*");
    t.equal(globbed.length, 2, "glob matches both .js and .qml siblings");
    t.match(globbed[0], /test-qore-singletons\.(js|qml)$/, "glob returns full paths");
    t.equal(Fs.glob("/no/such/dir/*").length, 0, "glob of missing dir is empty");
});

t.run("Fs: high-level copy / move / remove / trees", function () {
    var root = Sys.getenv("TMPDIR", "/tmp") + "/qorejs-fs-" + Crypto.randomUUID();
    t.ok(Fs.mkpath(root + "/sub"), "mkpath creates nested dirs");
    t.notEqual(Fs.list(root).indexOf("sub"), -1, "mkpath made sub/");

    // Seed a file via the QFile binding.
    var src = root + "/a.txt";
    var f = new QFile(src);
    t.ok(f.open(QIODevice.WriteOnly), "open seed file");
    f.write("payload");
    f.close();

    t.ok(Fs.copy(src, root + "/b.txt"), "copy file");
    t.notEqual(Fs.list(root).indexOf("b.txt"), -1, "copied file present");
    t.equal(Fs.copy(src, root + "/b.txt"), false, "copy over existing fails (no overwrite)");

    t.ok(Fs.move(root + "/b.txt", root + "/c.txt"), "move (rename) file");
    t.equal(Fs.list(root).indexOf("b.txt"), -1, "moved-from gone");
    t.notEqual(Fs.list(root).indexOf("c.txt"), -1, "moved-to present");

    t.ok(Fs.remove(root + "/c.txt"), "remove file");
    t.equal(Fs.list(root).indexOf("c.txt"), -1, "removed file gone");
    t.equal(Fs.remove(root + "/c.txt"), false, "remove missing file fails");

    // Put a file in sub/ then copy the whole tree.
    var sf = new QFile(root + "/sub/nested.txt");
    sf.open(QIODevice.WriteOnly); sf.write("x"); sf.close();
    var dst = root + "-copy";
    t.ok(Fs.copyTree(root, dst), "copyTree recurses");
    t.notEqual(Fs.walk(dst).join("\n").indexOf("/sub/nested.txt"), -1,
               "copyTree preserved nested file");
    t.equal(Fs.copyTree("/no/such/src", dst + "2"), false, "copyTree missing src fails");

    t.ok(Fs.removeTree(root), "removeTree removes populated dir");
    t.ok(Fs.removeTree(dst), "removeTree removes the copy");
    t.equal(Fs.list(root).length, 0, "tree gone after removeTree");
});

t.run("Mime: lookup by name / file / data", function () {
    var txt = Mime.mimeTypeForName("text/plain");
    t.equal(txt.name, "text/plain", "mimeTypeForName resolves name");
    t.equal(txt.valid, true, "known type is valid");
    t.notEqual(txt.suffixes.indexOf("txt"), -1, "text/plain suffixes include txt");
    t.equal(txt.preferredSuffix, "txt", "preferred suffix is txt");

    t.equal(Mime.suffixForType("application/json"), "json", "suffixForType(json)");

    var bogus = Mime.mimeTypeForName("application/x-not-a-real-type-xyz");
    t.equal(bogus.valid, false, "unknown name is invalid");

    // This very test file should sniff as a text type.
    var self = Mime.mimeTypeForFile(__filename);
    t.match(self.name, /^text\//, "this .js file sniffs as text/*");

    var data = Mime.mimeTypeForData(Bytes.fromHex("89504e470d0a1a0a"));
    t.equal(data.name, "image/png", "PNG magic bytes sniff as image/png");
});

t.summary();
