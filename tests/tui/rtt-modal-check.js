#!/usr/bin/env qorejs
// For test-rtt-cli-modal.sh: `tui`, typed at the prompt of examples/rtt-cli.js, without a terminal
// (QOREJS_TTY=buffer), with the device of rtt-fake.js. The prompt has the terminal already, so
// examples/RttShell.qml opens over it (core.openModal, lib/cli-tui.qml).
//
//   - it fills the screen, shows what the device prints, and keys get to the device
//   - Ctrl-D closes it, and the prompt works again
//   - what the device sends after that goes nowhere: a handler that was left connected would
//     print a "TypeError", which the shell script looks for
//   - Ctrl-C in the same input as `tui` cancels it, before it opens, and does not end the CLI
Sys.setenv("QOREJS_TTY", "buffer");

var cli = require("../../lib/cli");
var rttCli = require("../../examples/rtt-cli");
var fake = require("./rtt-fake");
var say = fake.say, fail = fake.fail;

var feed = fake.makeFeed();
if (!feed)
    fail("fake servers could not listen");

// As examples/rtt-cli.js makes it without arguments.
var ref = {};
var tool = rttCli.build(rttCli.modalHost(ref));
var region = cli.runTui(tool.core);
ref.region = region;

function type(text) { region.ttySendInput(text); }

// There is nothing to scroll in full screen: "split" has to become "mix".
var line = "tui mode=split" + fake.tcpOptions(feed);

setTimeout(function () {
    if (region.fullscreen)
        fail("the region started fullscreen");
    type(line + "\r");

    // It opens with the next turn of the event loop.
    setTimeout(function () {
        if (!feed.shellPeer || !feed.logPeer)
            fail("peers did not connect");
        if (!region.fullscreen)
            fail("the region did not go fullscreen for the modal\n" + region.inspect());

        feed.shellPeer.write(fake.SHELL_PROMPT + "help\r\n");
        feed.logPeer.write(fake.LOG_RECORD);

        setTimeout(function () {
            var screen = region.inspect();
            if (screen.indexOf("uart:~$") < 0)
                fail("the modal's shell pane did not render the prompt\n" + screen);
            if (screen.indexOf("connected") < 0)
                fail("the modal's status bar is missing\n" + screen);
            // "mix": the log is in the pane.
            if (screen.indexOf("sensor fault 42") < 0)
                fail("split did not degrade to mix (log record not in the pane)\n" + screen);
            if (screen.indexOf("\x1b") >= 0)
                fail("ANSI escapes leaked into the pane cells\n" + screen);

            type("kernel version\r");
            setTimeout(function () {
                var sent = feed.shellPeer.readAll().toString();
                if (sent !== "kernel version\r")
                    fail("the modal sent " + JSON.stringify(sent));

                // Closes the shell, not the CLI.
                type("\x04");
                setTimeout(function () {
                    if (region.fullscreen)
                        fail("Ctrl-D did not close the modal");
                    var back = region.inspect();
                    if (back.indexOf("uart:~$") >= 0)
                        fail("the modal is still rendered after close\n" + back);

                    // The region has one row, the prompt: what is above it is only in the output.
                    type("?\r");
                    setTimeout(function () {
                        var after = region.ttyCapturedOutput();
                        if (after.indexOf("probe") < 0)
                            fail("the prompt is not usable after the modal\n" +
                                 JSON.stringify(after.slice(-400)));

                        // Must reach nobody: the shell is closed, its channels are not.
                        feed.shellPeer.write(fake.SHELL_PROMPT + "post\r\n");
                        feed.logPeer.write("post-close log record\n");
                        setTimeout(function () {
                            type("open\r");
                            setTimeout(function () {
                                var live = region.ttyCapturedOutput();
                                if (live.indexOf("connected") < 0)
                                    fail("the prompt is not dispatching after " +
                                         "post-close device traffic\n" +
                                         JSON.stringify(live.slice(-400)));

                                // Ctrl-C comes before the shell opens.
                                type("tui mode=split" + fake.tcpOptions(feed) + "\r\x03");
                                setTimeout(function () {
                                    if (region.fullscreen)
                                        fail("a Ctrl-C batch opened the modal " +
                                             "instead of cancelling it");
                                    // A line more, so that the answer is out.
                                    type("?\r");
                                    setTimeout(function () {
                                        var tail = region.ttyCapturedOutput();
                                        if (tail.indexOf("tui: interrupted") < 0)
                                            fail("the cancelled modal request " +
                                                 "was not reported\n" +
                                                 JSON.stringify(tail.slice(-400)));
                                        if (tail.indexOf("probe") < 0)
                                            fail("the prompt is not usable after " +
                                                 "the cancelled modal\n" +
                                                 JSON.stringify(tail.slice(-400)));
                                        say("RTT-MODAL-OK");
                                        exit(0);
                                    }, 150);
                                }, 300);
                            }, 150);
                        }, 250);
                    }, 150);
                }, 200);
            }, 120);
        }, 200);
    }, 300);
}, 200);

setTimeout(function () { fail("timed out"); }, 15000);
