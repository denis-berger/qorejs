import QtQml
import Qore

// Proves the Qore singletons are reachable via `import Qore` (the host-portable
// seam), not just as qorejs JS globals. Runs under any QML host; the JS-global
// surface is covered by tests/test-qore-singletons.js.
QtObject {
    Component.onCompleted: {
        function fail(msg) { console.error("FAIL: " + msg); Qt.exit(1); }

        if (typeof Sys.pid !== "number" || Sys.pid <= 0) fail("Sys.pid");
        if (Sys.which("sh").length === 0) fail("Sys.which(sh)");
        if (Sys.cwd().length === 0) fail("Sys.cwd");

        var u = Crypto.randomUUID();
        if (u.length !== 36) fail("Crypto.randomUUID length " + u.length);
        var n = Crypto.randomInt(8);
        if (n < 0 || n >= 8) fail("Crypto.randomInt range");

        if (Bytes.toBase64("hi") !== "aGk=") fail("Bytes.toBase64");
        if (Bytes.toHex("AB") !== "4142") fail("Bytes.toHex");

        // Anchor to this .qml file's own directory (cwd-independent): strip the
        // file:// scheme and trailing slash off the resolved component URL.
        var dir = Qt.resolvedUrl(".").toString()
                    .replace(/^file:\/\//, "").replace(/\/$/, "");
        if (Fs.list(dir, ["*.qml"]).indexOf("test-qore-singletons.qml") < 0)
            fail("Fs.list");
        if (!Fs.walk(dir, ["*.sh"]).some(function (p) { return p.indexOf("/tui/") >= 0; }))
            fail("Fs.walk recursion");
        if (Fs.glob(dir + "/test-qore-singletons.*").length !== 2)
            fail("Fs.glob");

        // High-level fs round-trip in a scratch dir.
        var scratch = (Sys.getenv("TMPDIR", "/tmp")) + "/qorejs-qml-" + Crypto.randomUUID();
        if (!Fs.mkpath(scratch)) fail("Fs.mkpath");
        if (!Fs.copyTree(scratch, scratch + "-c")) fail("Fs.copyTree");
        if (!Fs.removeTree(scratch) || !Fs.removeTree(scratch + "-c")) fail("Fs.removeTree");

        if (Mime.mimeTypeForName("text/plain").preferredSuffix !== "txt")
            fail("Mime.mimeTypeForName");
        if (Mime.suffixForType("application/json") !== "json")
            fail("Mime.suffixForType");
        if (Mime.mimeTypeForData(Bytes.fromHex("89504e470d0a1a0a")).name !== "image/png")
            fail("Mime.mimeTypeForData");

        console.log("Qore singletons via import Qore: OK");
        Qt.exit(0);
    }
}
