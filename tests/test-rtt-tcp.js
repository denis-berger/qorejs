#!/usr/bin/env qorejs
// requires: jlink network
// Test the Qore.JLink TCP transport (plans/done/022-rtt-terminal.md rung 1) against two
// local QTcpServers standing in for openocd's `rtt server` channel pipes — no
// hardware, no openocd, no external binary.
//
// The important case is the mid-UTF-8 split: RTT bytes arrive in arbitrary
// chunks, so a multi-byte sequence routinely straddles two reads. That is the
// only way to exercise JsRttChannel's m_pending reassembly off-hardware.
var { QTcpServer } = require("qore:network");
var { RttSession } = require("qore:jlink");

function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 10000);

// --- fake openocd: one server per channel ------------------------------------
var shellSrv = new QTcpServer();
var logSrv = new QTcpServer();
assert(shellSrv.listen("127.0.0.1", 0), "shell server listens");
assert(logSrv.listen("127.0.0.1", 0), "log server listens");

var shellPeer = null, logPeer = null;
shellSrv.newConnection.connect(function () { shellPeer = shellSrv.nextPendingConnection(); ready(); });
logSrv.newConnection.connect(function () { logPeer = logSrv.nextPendingConnection(); ready(); });

// --- negative paths, before anything is open ---------------------------------
var s = new RttSession();
var shellCh = s.channel(0, 0);       // duplex
var logCh = s.channel(1);            // read-only (down < 0)

assert(s.channel(1) === logCh, "channel(up) is idempotent");
assert(logCh.up === 1 && logCh.down === -1, "read-only channel has down -1");
assert(shellCh.down === 0, "duplex channel keeps its down channel");
assert(shellCh.write("x") === -1, "write before open returns -1");

assert(s.open({ transport: "tcp" }) === false, "tcp without ports fails");
assert(s.open({ transport: "tcp", ports: { "x": 9090 } }) === false,
       "a non-numeric channel key fails");
assert(s.open({ transport: "tcp", ports: { 0: 999999 } }) === false,
       "an out-of-range port fails");

// --- open ---------------------------------------------------------------------
var ports = {};
ports[0] = shellSrv.serverPort();
ports[1] = logSrv.serverPort();
assert(s.open({ transport: "tcp", host: "127.0.0.1", ports: ports }) === true,
       "tcp open succeeds: " + s.errorString);
assert(s.connected === true, "session reports connected");
assert(s.transport === RttSession.Tcp, "transport resolved to Tcp");
assert(s.open({ transport: "tcp", ports: ports }) === false, "double open fails");

var accepted = 0;
function ready() { if (++accepted === 2) step1(); }

// --- 1. routing: bytes land on the right channel, and only that one ----------
var logTexts = [], shellTexts = [];
var logRaws = [];
logCh.textReceived.connect(function (t) { logTexts.push(t); });
logCh.dataReceived.connect(function (d) { logRaws.push(d); });
shellCh.textReceived.connect(function (t) { shellTexts.push(t); });

function step1() {
    logPeer.write("hello log\n");
    setTimeout(step2, 60);
}

function step2() {
    assert(logTexts.join("") === "hello log\n",
           "log channel got its bytes, got: " + JSON.stringify(logTexts.join("")));
    assert(shellTexts.length === 0, "shell channel got nothing");

    // --- 2. writeLine reaches the server byte-exact, with \n and no \r --------
    shellPeer.readyRead.connect(function () {
        var got = shellPeer.readAll().toString();
        assert(got === "help\n", "writeLine sent 'help\\n', got: " + JSON.stringify(got));
        step3();
    });
    assert(shellCh.writeLine("help") > 0, "writeLine reports bytes written");
}

// --- 3. the mid-UTF-8 split ---------------------------------------------------
// "temp 25°C ok ✓\n" — ° is C2 B0, ✓ is E2 9C 93. The cut lands between 9C and
// 93, i.e. INSIDE the ✓ sequence.
var bytes = [0x74,0x65,0x6d,0x70,0x20,0x32,0x35, 0xC2,0xB0, 0x43,0x20,0x6f,0x6b,0x20,
             0xE2,0x9C,0x93, 0x0a];
var CUT = 16;

function step3() {
    logTexts.length = 0;
    logRaws.length = 0;
    logPeer.write(new Uint8Array(bytes.slice(0, CUT)).buffer);
    // A separate loop turn, so the two halves arrive as two readyRead
    // deliveries rather than being coalesced into one.
    setTimeout(function () {
        logPeer.write(new Uint8Array(bytes.slice(CUT)).buffer);
        setTimeout(step4, 80);
    }, 60);
}

function step4() {
    var joined = logTexts.join("");
    assert(joined === "temp 25°C ok ✓\n",
           "split UTF-8 reassembles, got: " + JSON.stringify(joined));
    assert(joined.indexOf("�") === -1, "no replacement character");
    // If this is 1, the writes were coalesced and the test proved nothing —
    // report it rather than passing vacuously.
    assert(logTexts.length === 2,
           "the payload really did arrive in two deliveries (got " + logTexts.length + ")");
    assert(logTexts[0] === "temp 25°C ok ",
           "the incomplete sequence was withheld, got: " + JSON.stringify(logTexts[0]));

    // dataReceived is byte-exact-as-read, textReceived is complete-only.
    var rawTotal = 0;
    for (var i = 0; i < logRaws.length; i++) rawTotal += logRaws[i].byteLength;
    assert(rawTotal === bytes.length, "raw bytes are delivered in full");
    assert(logRaws[0].byteLength === CUT, "the first raw chunk is unbuffered");

    step5();
}

// --- 4. the fatal path: one dead socket ends the session, exactly once --------
var errors = 0, closes = 0, connectedAtClose = true;
function step5() {
    s.error.connect(function () { errors++; });
    s.closed.connect(function () { closes++; connectedAtClose = s.connected; });
    logPeer.close();
    setTimeout(step6, 500);      // the shell channel has 250 ms for its last lines
}

function step6() {
    assert(errors === 1, "error fired exactly once, got " + errors);
    assert(closes === 1, "closed fired exactly once, got " + closes);
    assert(connectedAtClose === false, "connected is false by the time closed fires");
    assert(s.errorString.length > 0, "errorString describes the failure");

    // close() after a fatal is a no-op, not a second teardown.
    s.close();
    assert(closes === 1, "close() after a fatal error does not re-emit closed");

    console.log("test-rtt-tcp: all pass");
    exit(0);
}
