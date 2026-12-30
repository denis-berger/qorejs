#!/usr/bin/env qorejs
// For test-rtt-tui.sh: the verb `tui` of examples/rtt-cli.js, without a terminal
// (QOREJS_TTY=buffer), with the device of rtt-fake.js.
//
// argv[1] = "split" (default), "mix" or "both"
Sys.setenv("QOREJS_TTY", "buffer");

var rttCli = require("../../examples/rtt-cli");
var fake = require("./rtt-fake");
var say = fake.say, fail = fake.fail;

var mode = (argv.length >= 2 && argv[1]) ? argv[1] : "split";

var feed = fake.makeFeed();
if (!feed)
    fail("fake servers could not listen");

// As it is typed in a shell.
var tool = rttCli.build(rttCli.oneShotHost());
var line = "tui mode=" + mode + " shell-rows=10" + fake.tcpOptions(feed);
var res = tool.core.dispatchOk(line);
if (!res.ok)
    fail("tui verb: " + res.text);
if (!tool.rtt.session.connected)
    fail("open: " + tool.rtt.session.errorString);
var ui = tool.rtt.ui;
if (!ui)
    fail("the tui verb did not instantiate rtt-tui.qml");

setTimeout(function () {
    if (!feed.shellPeer || !feed.logPeer)
        fail("peers did not connect");
    var shellPeer = feed.shellPeer, logPeer = feed.logPeer;

    // In one piece: with "split" it goes straight to the terminal.
    logPeer.write(fake.LOG_RECORD);
    setTimeout(function () {
        shellPeer.write(fake.SHELL_PROMPT + "help\r\nPlease press the <Tab> button\n");

        setTimeout(function () {
            var screen = ui.inspect();
            var captured = ui.ttyCapturedOutput();

            // In colour, not with the escape sequences as text.
            if (screen.indexOf("uart:~$") < 0)
                fail("shell pane did not render the prompt\n" + screen);
            if (screen.indexOf("Please press the") < 0)
                fail("shell pane did not render the device output\n" + screen);
            if (screen.indexOf("\x1b") >= 0 || screen.indexOf("[32m") >= 0)
                fail("ANSI escapes leaked into the shell pane cells\n" + screen);

            if (screen.indexOf("connected") < 0)
                fail("status bar does not show the connection state\n" + screen);

            // Where the log is, is the difference between the modes.
            var inPane = screen.indexOf("sensor fault 42") >= 0;
            var inScrollback = captured.indexOf("sensor fault 42") >= 0;
            if (mode === "mix") {
                if (!inPane) fail("mix: log not interleaved into the pane\n" + screen);
            } else if (mode === "both") {
                if (!inPane) fail("both: log not interleaved into the pane\n" + screen);
                if (!inScrollback) fail("both: log did not reach the host scrollback");
            } else {
                // Above the region, and not in it.
                if (!inScrollback)
                    fail("split: log record did not reach the host scrollback");
                if (inPane)
                    fail("split: log record leaked into the shell pane\n" + screen);
            }

            // Goes to the device with "\r"; it is on the screen when the device sends it back.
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
