#!/usr/bin/env qorejs
// requires: jlink network
// examples/rtt-cli.js — the `rtt` hierarchical CLI (plans/023-rtt-cli.md), driven
// IN-PROCESS: the example exports build(host), so the verbs run against a fake
// host that captures output instead of writing to stdout and exiting.
//
// No hardware and no openocd: the TCP transport talks to local QTcpServers, and
// the "no library" path is provoked with an explicit library-path that cannot
// load (an explicitly named path is authoritative — the search does not fall
// through to /opt/SEGGER — which is the only way a machine that HAS the library
// can test the absent case).
var { QTcpServer } = require("qore:network");
var rttCli = require("../examples/rtt-cli");

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 15000);

// A host that records instead of printing/exiting (the one-shot host's contract,
// minus the process effects).
function fakeHost() {
    var h = {
        modal: false,
        outs: [], errs: [], code: null, held: false,
        out: function (t) { h.outs.push(String(t)); },
        err: function (t) { h.errs.push(String(t)); },
        hold: function () { h.held = true; },
        holding: function () { return h.held; },
        finish: function (c) { if (h.code === null) h.code = c || 0; }
    };
    return h;
}

// --- 1. the tree: verbs, submenus, help -------------------------------------
var h1 = fakeHost();
var t1 = rttCli.build(h1);
var help = t1.core.dispatch("?");
var verbs = ["probe", "tap", "exec", "tui", "open", "close"];
for (var i = 0; i < verbs.length; i++)
    assert(help.indexOf(verbs[i]) >= 0, "root help lists '" + verbs[i] + "': " + help);
assert(help.indexOf("session") >= 0 && help.indexOf("status") >= 0,
       "root help lists the submenus: " + help);

// Custom verbs on a CONTAINER root (the cli.js extension this needs) — without
// it the root would have to be a singleton and lose /session + /status.
assert(t1.core.root.kind === "container", "the root is a container");
assert(t1.core.node("/session") !== null, "/session exists");
assert(t1.core.node("/status") !== null, "/status exists");

// Verb help comes from the declaration (the second cli.js extension).
assert(t1.core.dispatch("probe ?").indexOf("exits 0 only when connected") >= 0,
       "probe ? explains itself");
assert(t1.core.dispatch("tap ?").indexOf("RAW capture") >= 0, "tap ? explains itself");
assert(t1.core.dispatch("nosuchverb ?").indexOf("no help") >= 0,
       "an unknown verb still says 'no help'");

// A typo'd option is refused, not silently ignored — in a debug tool a quietly
// dropped `chanel=1` is worse than a failure.
var typo = t1.core.dispatchOk("probe chanel=1");
assert(typo.ok === false, "an unknown option is refused");
assert(typo.text.indexOf("chanel") >= 0, "the refusal names it: " + typo.text);
assert(t1.core.dispatchOk("tap channel=1 nosuch=2").text.indexOf("nosuch") >= 0,
       "a verb's own options are accepted, a typo beside them is not");

// Tab completion reaches the custom verbs.
var comp = t1.core.complete("pro", 3);
assert(comp.candidates.indexOf("probe") >= 0, "completion offers 'probe'");

// --- 2. /session: set, print, export/import round-trip -----------------------
assert(t1.core.dispatchOk("/session set device=NRF52840_XXAA speed=8000").ok,
       "set on the session singleton");
assert(t1.config().device === "NRF52840_XXAA", "the config row carries the write");
assert(t1.config().speed === 8000, "int fields coerce");
assert(!t1.core.dispatchOk("/session set speed=fast").ok, "a bad int is refused");
assert(!t1.core.dispatchOk("/session set transport=carrier-pigeon").ok,
       "a bad enum is refused");

var profile = t1.core.dispatch("/session export");
assert(profile.indexOf("device=NRF52840_XXAA") >= 0, "export carries the device");
assert(profile.indexOf("speed=8000") >= 0, "export carries the speed");

// The saved profile replays into a FRESH tree — the connection profile claim.
var h2 = fakeHost();
var t2 = rttCli.build(h2);
assert(t2.config().device === "", "a fresh tree starts from the defaults");
assert(t2.core.replay(profile).ok, "the profile replays");
assert(t2.config().device === "NRF52840_XXAA" && t2.config().speed === 8000,
       "the replayed profile reproduces the config");

// --- 3. probe with a library that cannot load --------------------------------
var h3 = fakeHost();
var t3 = rttCli.build(h3);
var probeRes = t3.core.dispatchOk(
    "probe transport=jlink device=NRF52840_XXAA library-path=/nonexistent/libjlinkarm.so");
assert(probeRes.ok === false, "probe against an absent library is a failure (exit 1)");
var report = h3.outs.join("\n");
assert(report.indexOf("connected") >= 0 && report.indexOf("transport") >= 0,
       "probe prints a key/value table:\n" + report);
// grep-able: one key per line, key first. The pin is authoritative — the search
// does not fall through to /opt/SEGGER — so this never touches a real probe,
// which is what makes the case testable on a machine that HAS the library.
assert(/^connected +false$/m.test(report), "connected is greppable:\n" + report);
assert(report.indexOf("/nonexistent/libjlinkarm.so") >= 0,
       "the error row names the library path that was pinned:\n" + report);

// --- 4. fake openocd, then probe + exec over TCP -----------------------------
var shellSrv = new QTcpServer();
assert(shellSrv.listen("127.0.0.1", 0), "fake shell server listens");
var shellPeer = null;
shellSrv.newConnection.connect(function () {
    shellPeer = shellSrv.nextPendingConnection();
    shellPeer.readyRead.connect(function () {
        var got = shellPeer.readAll().toString();
        assert(got === "kernel version\n",
               "exec sent the command byte-exact, got " + JSON.stringify(got));
        // A Zephyr shell ECHOES what it receives, then answers in colour.
        shellPeer.write("kernel version\r\n");
        setTimeout(function () {
            shellPeer.write("\x1b[32mZephyr version 4.4.1\x1b[0m\r\n");
        }, 20);
    });
});

var h4 = fakeHost();
var t4 = rttCli.build(h4);
var port = shellSrv.serverPort();
var tcpArgs = "transport=tcp shell-port=" + port + " shell-channel=0 log-channel=0";

var pr = t4.core.dispatchOk("probe " + tcpArgs);
assert(pr.ok === true, "probe over tcp succeeds: " + h4.outs.join("\n"));
assert(h4.outs.join("\n").indexOf("connected           true") >= 0 ||
       /^connected +true$/m.test(h4.outs.join("\n")),
       "probe reports connected:\n" + h4.outs.join("\n"));

// /status is the LIVE session reflected from its Q_PROPERTYs — a different node
// from /session (config the user typed vs state the device reports).
var status = t4.core.dispatch("/status print");
assert(status.indexOf("connected") >= 0, "/status lists the live properties");
assert(status.indexOf("true") >= 0, "/status shows the live connected state");

// exec: the reply arrives asynchronously; the verb returns at once and settles
// through host.finish().
var execRes = t4.core.dispatchOk("exec cmd=kernel version");
assert(execRes.ok === true, "exec dispatch returns ok: " + JSON.stringify(execRes));
assert(h4.held === true, "exec held the event loop");

setTimeout(function () {
    assert(h4.code === 0, "exec finished with code 0, got " + h4.code);
    var reply = h4.outs[h4.outs.length - 1];
    assert(reply.indexOf("Zephyr version 4.4.1") >= 0,
           "exec printed the device reply, got " + JSON.stringify(reply));
    assert(reply.indexOf("kernel version") < 0,
           "the device's echo was dropped, got " + JSON.stringify(reply));
    assert(reply.indexOf("\x1b") < 0,
           "ANSI was stripped for a clean grep, got " + JSON.stringify(reply));

    // --- 5. inside the modal shell, `tui` runs as a fullscreen modal ---------
    // cli.runTui owns the controlling terminal, so the TUI cannot be a second
    // InlineRegion: the verb asks the front-end for a modal (core.openModal)
    // instead. A fake handler stands in for lib/cli-tui.qml, so this needs no
    // terminal at all.
    var hm = rttCli.modalHost({});
    var tm = rttCli.build(hm);
    var reqs = [];
    tm.core.setModalHandler(function (url, props, settle, fail) {
        reqs.push({ url: url, props: props, settle: settle, fail: fail });
    });
    var tuiRes = tm.core.dispatchOk("tui");
    assert(tuiRes.ok === true, "tui inside the modal shell is accepted");
    assert(reqs.length === 1, "the verb requested exactly one modal");
    assert(/RttShell\.qml$/.test(reqs[0].url),
           "the modal document is RttShell.qml, not the InlineRegion host: " +
           reqs[0].url);
    // split has no scrollback to write to while the region is fullscreen, so it
    // degrades to mix — visibly, in the verb's own output. The same holds for
    // both, whose scrollback half would otherwise be dropped quietly.
    assert(reqs[0].props.mode === "mix", "split degraded to mix, got " +
           reqs[0].props.mode);
    assert(tuiRes.text.indexOf("mix") >= 0,
           "the degrade is reported: " + JSON.stringify(tuiRes.text));
    var both = tm.core.dispatchOk("tui mode=both");
    assert(both.ok === true && reqs[1].props.mode === "mix",
           "both degraded to mix, got " + reqs[1].props.mode);
    assert(both.text.indexOf("both") >= 0 && both.text.indexOf("mix") >= 0,
           "the both degrade is reported: " + JSON.stringify(both.text));
    var explicit = tm.core.dispatchOk("tui mode=mix");
    assert(explicit.ok === true && reqs[2].props.mode === "mix",
           "an explicit mix is passed through unchanged");
    assert(explicit.text === "", "no note when nothing degraded");
    // Verb-own int options skip the schema check, so a non-numeric scrollback
    // must be refused here — a NaN reaches QML as 0 (zero history), silently.
    var bad = tm.core.dispatchOk("tui scrollback=abc");
    assert(bad.ok === false, "a non-numeric scrollback is refused");
    assert(JSON.stringify(bad).indexOf("scrollback") >= 0,
           "the refusal names the option: " + JSON.stringify(bad));

    // --- 6. argv is one CLI line; --flags are refused with a pointer ---------
    assert(rttCli.argvLine(["--help"]).line === "?", "--help becomes '?'");
    assert(rttCli.argvLine(["-h"]).line === "?", "-h becomes '?'");
    assert(rttCli.argvLine(["tui", "--mode", "split"]).error !== undefined,
           "a --flag is refused");
    assert(rttCli.argvLine(["tui", "--mode"]).error.indexOf("field=value") >= 0,
           "the refusal names the field=value form");
    assert(rttCli.argvLine(["exec", "cmd=kernel version", "echo", "a b"]).line === 'exec cmd="kernel version" echo a b',
           "an option keeps the quotes the shell took, the words of the command do not get any");
    assert(rttCli.argvLine(["tui", "mode=split"]).line === "tui mode=split",
           "argv joins into one dispatch line");

    console.log("test-rtt-cli: all pass");
    exit(0);
}, 900);
