#!/usr/bin/env qorejs
// Helper for test-rtt-tui.sh — drives examples/rtt-tui.qml headless
// (QOREJS_TTY=buffer) against two local fake `rtt server` pipes, so the whole
// example is covered end to end with no terminal, no openocd and no hardware.
//
// argv[1] = layout mode: "split" (default) or "mix".
//
// The fake servers run in this process; nothing here turns on tracker
// retention, so a local listener is fine.
Sys.setenv("QOREJS_TTY", "buffer");

var { QTcpServer } = require("qore:network");
var { RttSession } = require("qore:jlink");

var mode = (argv.length >= 2 && argv[1]) ? argv[1] : "split";

// Route the verdict through a QFile so it is independent of any console
// handling under the buffer tty.
function say(m) {
    var f = new QFile("/dev/stdout");
    f.open(QIODevice.WriteOnly);
    f.write(m + "\n");
    f.close();
}
function fail(m) { say("FAIL: " + m); exit(1); }

var shellSrv = new QTcpServer();
var logSrv = new QTcpServer();
if (!shellSrv.listen("127.0.0.1", 0) || !logSrv.listen("127.0.0.1", 0))
    fail("fake servers could not listen");

var shellPeer = null, logPeer = null;
shellSrv.newConnection.connect(function () { shellPeer = shellSrv.nextPendingConnection(); });
logSrv.newConnection.connect(function () { logPeer = logSrv.nextPendingConnection(); });

var session = new RttSession();
var shellChannel = session.channel(0, 0);
var logChannel = session.channel(1);
var ports = {};
ports[0] = shellSrv.serverPort();
ports[1] = logSrv.serverPort();
if (!session.open({ transport: "tcp", host: "127.0.0.1", ports: ports }))
    fail("open: " + session.errorString);

var comp = Qt.createComponent("file://" + __dirname + "/../../examples/rtt-tui.qml");
if (comp.status === 3)
    fail("rtt-tui.qml: " + comp.errorString());
var ui = comp.createObject(null, {
    session: session,
    logChannel: logChannel,
    shellChannel: shellChannel,
    mode: mode,
    shellRowsHint: 10
});
if (ui === null)
    fail("could not instantiate rtt-tui.qml");

setTimeout(function () {
    if (!shellPeer || !logPeer)
        fail("peers did not connect");

    // A Zephyr-shaped log line, ANSI-coloured as CONFIG_LOG_BACKEND_SHOW_COLOR
    // emits it. (The emulator's mid-escape split handling is covered by
    // terminal-vt-check.js; here the log rides root.log() in split mode, which
    // has no reassembly, so one write keeps the record contiguous.)
    logPeer.write("\x1b[1;31m[00:00:01.234,000] <err> main: sensor fault 42\x1b[0m\n");
    setTimeout(function () {
        // Shell response: a coloured prompt + a help line, ANSI-coloured exactly
        // as the device shell emits (the emulator must render, not strip).
        shellPeer.write("\x1b[32muart:~$ \x1b[0mhelp\r\nPlease press the <Tab> button\n");

        setTimeout(function () {
            var screen = ui.inspect();
            var captured = ui.ttyCapturedOutput();

            // The shell pane rendered the device's output — escapes CONSUMED
            // into cell colours, not leaked as text.
            if (screen.indexOf("uart:~$") < 0)
                fail("shell pane did not render the prompt\n" + screen);
            if (screen.indexOf("Please press the") < 0)
                fail("shell pane did not render the device output\n" + screen);
            if (screen.indexOf("\x1b") >= 0 || screen.indexOf("[32m") >= 0)
                fail("ANSI escapes leaked into the shell pane cells\n" + screen);

            // The status bar knows where it is connected.
            if (screen.indexOf("connected") < 0)
                fail("status bar does not show the connection state\n" + screen);

            // Log routing IS the difference between the modes.
            var inPane = screen.indexOf("sensor fault 42") >= 0;
            var inScrollback = captured.indexOf("sensor fault 42") >= 0;
            if (mode === "mix") {
                // The emulator gets it (interleaved with the prompt); the host
                // scrollback does not.
                if (!inPane) fail("mix: log not interleaved into the pane\n" + screen);
            } else if (mode === "both") {
                // Each way: live chronology in the pane AND durable history above.
                if (!inPane) fail("both: log not interleaved into the pane\n" + screen);
                if (!inScrollback) fail("both: log did not reach the host scrollback");
            } else {
                // Split: the log scrolled into the HOST terminal above the region
                // (root.log wrote it raw, ANSI intact) and must NOT be in the
                // shell region's cells.
                if (!inScrollback)
                    fail("split: log record did not reach the host scrollback");
                if (inPane)
                    fail("split: log record leaked into the shell pane\n" + screen);
            }

            // Typing into the prompt reaches the device as raw bytes (Enter is a
            // "\r"), and is NOT echoed locally — the device's echo is the only
            // transcript.
            ui.ttySendInput("kernel version\r");
            setTimeout(function () {
                var sent = shellPeer.readAll().toString();
                if (sent !== "kernel version\r")
                    fail("prompt sent " + JSON.stringify(sent) + ", expected 'kernel version\\r'");

                say("RTT-TUI-OK " + mode);
                exit(0);
            }, 120);
        }, 150);
    }, 80);
}, 150);

setTimeout(function () { fail("timed out"); }, 8000);
