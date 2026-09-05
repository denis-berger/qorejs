#!/usr/bin/env qorejs
// Helper for test-rtt-cli-modal.sh — the `tui` verb typed at the rtt CLI's own
// modal shell, driven headless (QOREJS_TTY=buffer) against two local fake `rtt
// server` pipes (tests/tui/rtt-fake.js). No terminal, no openocd, no hardware.
//
// This is the path that used to be REFUSED: cli.runTui already owns the
// controlling terminal, so the TUI runs as a fullscreen MODAL over the CLI's own
// InlineRegion (core.openModal -> lib/cli-tui.qml -> examples/RttShell.qml)
// rather than as a second region. What it pins:
//   - the line is typed at the prompt, so the front-end path is covered too
//   - the region goes fullscreen and the shell pane renders the device's ANSI
//   - keystrokes reach the device while the modal is up
//   - Ctrl-D closes the MODAL, not the session: the prompt comes back and the
//     next dispatch still works
//   - closing the modal DISCONNECTS the pane's channel handlers: the session
//     stays open, so device traffic after Ctrl-D must dispatch nothing (a
//     stale handler prints "TypeError" and dies on the process output — the
//     shell wrapper greps for it)
//   - a Ctrl-C batched with the line that requested the modal (paste, macro)
//     cancels the pending modal instead of quitting the whole CLI — the
//     request is parked one loop turn before it opens, and that window used to
//     fall through to Qt.quit()
Sys.setenv("QOREJS_TTY", "buffer");

var cli = require("../../lib/cli");
var rttCli = require("../../examples/rtt-cli");
var fake = require("./rtt-fake");
var say = fake.say, fail = fake.fail;

var feed = fake.makeFeed();
if (!feed)
    fail("fake servers could not listen");

// The modal shell, exactly as `qorejs examples/rtt-cli.js` with no args builds it.
var ref = {};
var tool = rttCli.build(rttCli.modalHost(ref));
var region = cli.runTui(tool.core);
ref.region = region;

function type(text) { region.ttySendInput(text); }

// mode=split is deliberate: inside the modal there is no scrollback to write to,
// so the verb must degrade it to mix rather than drop the records.
var line = "tui mode=split" + fake.tcpOptions(feed);

setTimeout(function () {
    if (region.fullscreen)
        fail("the region started fullscreen");
    type(line + "\r");

    // The modal opens one loop turn after the dispatch unwinds (cli-tui.qml
    // parks the request on a zero-interval Timer).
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
            // split degraded to mix, so the log record lands in the pane.
            if (screen.indexOf("sensor fault 42") < 0)
                fail("split did not degrade to mix (log record not in the pane)\n" + screen);
            if (screen.indexOf("\x1b") >= 0)
                fail("ANSI escapes leaked into the pane cells\n" + screen);

            // Keys reach the device while the modal owns them.
            type("kernel version\r");
            setTimeout(function () {
                var sent = feed.shellPeer.readAll().toString();
                if (sent !== "kernel version\r")
                    fail("the modal sent " + JSON.stringify(sent));

                // Ctrl-D ends the MODAL, not the CLI session.
                type("\x04");
                setTimeout(function () {
                    if (region.fullscreen)
                        fail("Ctrl-D did not close the modal");
                    var back = region.inspect();
                    if (back.indexOf("uart:~$") >= 0)
                        fail("the modal is still rendered after close\n" + back);

                    // The prompt is live again: dispatch one more line. A
                    // 1-row region renders only the prompt, so the transcript
                    // is in the captured tty stream, not in the cells.
                    type("?\r");
                    setTimeout(function () {
                        var after = region.ttyCapturedOutput();
                        if (after.indexOf("probe") < 0)
                            fail("the prompt is not usable after the modal\n" +
                                 JSON.stringify(after.slice(-400)));

                        // Stale-handler probe: the session and its channels are
                        // still very much alive — device traffic after the close
                        // must reach NOTHING (the modal disconnected its
                        // handlers in Component.onDestruction). A stale handler
                        // throws on the process output; the wrapper greps for
                        // "TypeError", and here the transcript must show the
                        // prompt still working beside it.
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

                                // Paste-batch Ctrl-C: "\r" dispatches the tui
                                // line, the batched \x03 lands in the one-loop-
                                // turn window before the modal Timer fires. It
                                // must cancel the pending modal (the verb's
                                // catch reports it), never quit the CLI.
                                type("tui mode=split" + fake.tcpOptions(feed) + "\r\x03");
                                setTimeout(function () {
                                    if (region.fullscreen)
                                        fail("a Ctrl-C batch opened the modal " +
                                             "instead of cancelling it");
                                    // Drain microtasks through a dispatch, then
                                    // read the verb's report.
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
