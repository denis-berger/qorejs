#!/usr/bin/env qorejs
// What the renderer sends, played back into a Terminal widget (review findings R9-4,
// R9-13, R9-14): wide characters half covered by a popup, 16 colors, and messages
// above an inline region.
//
// The parent collects the output of two child processes, one screen each.
if (argv[1] === "screen" || argv[1] === "region") {
    Sys.setenv("QOREJS_TTY", "buffer");
    var doc = argv[1] === "screen" ? "render-cells" : "inline-log-lines";
    var comp = Qt.createComponent("file://" + __dirname + "/fixtures/" + doc + ".qml");
    if (comp.status === 3) { console.error(comp.errorString()); exit(1); }
    var ui = comp.createObject(null);
    var steps = argv[1] === "screen"
        ? [function () { ui.popup.visible = true; }, function () { ui.popup.visible = false; }]
        : [function () { ui.messages(); }];
    var frames = [];
    (function step() {
        setTimeout(function () {
            frames.push(ui.ttyCapturedOutput());
            if (steps.length) { steps.shift()(); return step(); }
            var f = new QFile(argv[2]);
            f.open(QIODevice.WriteOnly);
            f.write(JSON.stringify(frames));
            f.close();
            exit(0);
        }, 80);
    })();
} else {
    var failed = 0;
    function check(what, got, want) {
        got = JSON.stringify(got), want = JSON.stringify(want);
        if (got === want) return;
        failed++;
        console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want);
    }

    function frames(which) {
        var file = dir.filePath(which), p = new QProcess();
        p.start("/proc/self/exe", [__filename, which, file]);
        if (!p.waitForFinished(10000) || p.exitCode() !== 0) {
            console.error("FAIL: " + which + ": " + p.readAllStandardError());
            exit(1);
        }
        var f = new QFile(file);
        f.open(QIODevice.ReadOnly);
        var text = f.readAll();
        f.close();
        return JSON.parse(String(text));
    }
    var dir = new QTemporaryDir(), screen = frames("screen"), region = frames("region");

    Sys.setenv("QOREJS_TTY", "buffer");
    var tc = Qt.createComponent("file://" + __dirname + "/fixtures/terminal-vt.qml");
    var term = tc.createObject(null).vt;
    function row(i) { return term.rowText(i, 0); }

    setTimeout(function () {
        term.write(screen[0]);
        check("characters of one and two cells", row(2), "Größe 20 °C • ok ─ 👍|end");
        check("16 colors: dark gray, red, bright red",
              [term.cellAt(0, 3).fg, term.cellAt(0, 4).fg, term.cellAt(0, 5).fg], [0x7f7f7f, 0xcd0000, 0xff0000]);

        term.write("\x1bc" + screen[1]);
        check("a popup over wide characters, left of it", row(0).slice(0, 2), "日本");
        check("and right of it", [term.cellAt(20, 0).ch, term.cellAt(12, 0).ch], ["|".charCodeAt(0), 0x65e5]);
        term.write("\x1bc" + screen[2]);
        check("the popup gone", [row(0), row(1)], ["日本日本日本日本日本|end", "abcdefghijklmnopqrst|end"]);

        term.write("\x1bc" + region[1]);
        var all = [], total = term.scrollbackRows() + 24;
        for (var off = term.scrollbackRows(); off > 0; off--) all.push(term.rowText(0, off));
        for (var i = 0; i < 24; i++) all.push(row(i));
        var first = all.indexOf("one");
        check("messages above an inline region", all.slice(first), ["one", "two-1", "two-2", "two-3", "three",
              "L".repeat(80), "L".repeat(50) + "END", "five-1", "five-2", "five-3", "five-4", "five-5", "six",
              "red", "last", "REGION-A", "REGION-B", "REGION-C"]);
        check("the color of one is not that of the next", term.cellAt(0, 20).fg, -1);
        exit(failed ? 1 : 0);
    }, 50);
    setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 25000);
}
