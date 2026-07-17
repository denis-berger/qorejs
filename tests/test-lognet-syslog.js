#!/usr/bin/env qorejs
// requires: network lognet
// Qore.LogNet NetworkBackend (plan §7.3, syslog format): RFC 5424 wire frames.
// In-process loopback — a QTcpServer (qore:network) receives what a
// NetworkBackend (qore:lognet) sends, so no external listener (nc/rsyslog).
// Covers: PRI = facility·8 + severity for the FULL severity table
// (Debug/Info/Warning/Critical); facility default (local0), case-insensitive
// token (LOCAL3), and unknown-token fallback (bogus -> local0); UTC timestamp
// shape; derived HOSTNAME/APP-NAME/PROCID; category in STRUCTURED-DATA (with
// `]` escape); CR/LF sanitize in MSG; and the inherited static filter.
var { QTcpServer } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

// Three loopback servers so the three backends (different facilities) stay
// isolated: A=local0 (default), B=LOCAL3 (case-insensitive), C=bogus (fallback).
function makeServer() {
    var s = new QTcpServer();
    if (!s.listen("127.0.0.1", 0)) fail("server listen");
    var buf = { text: "" };
    s.newConnection.connect(function () {
        var conn = s.nextPendingConnection();
        conn.readyRead.connect(function () {
            buf.text += String(conn.readAll());   // QByteArray -> UTF-8
        });
    });
    return { server: s, port: s.serverPort(), buf: buf };
}
var localA = makeServer();
var localB = makeServer();
var localC = makeServer();

// Backend A — default facility local0 (=16). Explicit allowlist (default off):
// "net" ≥ wrn (so inf is dropped), "diag" ≥ dbg, "a]b" ≥ wrn. Severity coverage
// comes from diag.dbg/inf crossing the wire alongside net.wrn/err.
var nbA = new NetworkBackend();
nbA.host = "127.0.0.1"; nbA.port = localA.port; nbA.format = "syslog";
nbA.setFilter("net", "wrn");
nbA.setFilter("diag", "dbg");
nbA.setFilter("a]b", "wrn");
nbA.setDefaultLevel("off");
Log.addBackend(nbA);

// Backend B — facility given UPPERCASE: facilityCode must fold to local3 (=19).
var nbB = new NetworkBackend();
nbB.host = "127.0.0.1"; nbB.port = localB.port; nbB.format = "syslog"; nbB.facility = "LOCAL3";
Log.addBackend(nbB);

// Backend C — unrecognized facility token: must warn + fall back to local0 (=16).
// Tight filter (default off) so only one record reaches it -> one qWarning,
// not a per-record flood (the warn is expected stderr, the test asserts PRI).
var nbC = new NetworkBackend();
nbC.host = "127.0.0.1"; nbC.port = localC.port; nbC.format = "syslog"; nbC.facility = "bogus";
nbC.setFilter("fac", "wrn");
nbC.setDefaultLevel("off");
Log.addBackend(nbC);

var net = Log.get("net");
var diag = Log.get("diag");
var odd = Log.get("a]b");
var fac = Log.get("fac");

net.inf("DROP_ME_below_filter");          // A drops (net < wrn); B emits
net.wrn("KEEP_WARN");                     // local0=132 / local3=156
net.err("KEEP_ERR");                      // local0=131 / local3=155
diag.dbg("DEBUG_MSG");                    // local0=135 / local3=159  (Debug=7)
diag.inf("INFO_MSG");                     // local0=134 / local3=158  (Info=6)
net.wrn("multi\nline end");               // CR/LF sanitize: MSG "multi line end"
odd.wrn("ESC_CHECK");                     // SD [meta category="a\]b"]
fac.wrn("FAC_BOGUS");                     // C only: bogus->local0 PRI 132

// RFC 5424 grammar: <PRI>1 TS HOST APP PROCID MSGID SD MSG  (MSGID fixed "-").
// SD allows a backslash-escaped `]` inside the value (the load-bearing escape).
var re = /^<(\d+)>1 (\S+) (\S+) (\S+) (\S+) - (\[(?:\\.|[^\]])*\]|-) (.*)$/;
var tsRe = /^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3}Z$/;

function parseLines(text) {
    return text.split("\n").filter(function (s) { return s.length > 0; });
}

setTimeout(function () {
    function check(buf, needle, pri, label) {
        var lines = parseLines(buf.text);
        var line = null;
        for (var i = 0; i < lines.length; ++i)
            if (lines[i].indexOf(needle) !== -1) { line = lines[i]; break; }
        if (!line) fail(label + ": record '" + needle + "' missing in: " + buf.text);
        var m = re.exec(line);
        if (!m) fail(label + ": not RFC 5424 — " + line);
        if (m[1] !== String(pri)) fail(label + ": PRI " + m[1] + " != " + pri + " — " + line);
        if (!tsRe.test(m[2])) fail(label + ": bad timestamp " + m[2] + " — " + line);
        if (m[3] === "-" || m[4] === "-") fail(label + ": empty host/app — " + line);
        if (!/^\d+$/.test(m[5])) fail(label + ": procid not numeric — " + line);
        return m;
    }

    // --- Backend A (local0): filtered, default-facility, full severity table. ---
    if (localA.buf.text.indexOf("DROP_ME") !== -1)
        fail("filtered record leaked over the wire (A)");
    // 6 frames: KEEP_WARN, KEEP_ERR, DEBUG_MSG, INFO_MSG, multi-line, ESC_CHECK.
    // An unsanitized \n or an unescaped `]` in SD would split a frame and raise this.
    if (parseLines(localA.buf.text).length !== 6)
        fail("expected 6 A-frames, got " + parseLines(localA.buf.text).length + ": " + localA.buf.text);

    check(localA.buf, "KEEP_WARN", 132, "A wrn");   // local0·8 + Warning(4)
    check(localA.buf, "KEEP_ERR", 131, "A err");    // local0·8 + Error(3)
    check(localA.buf, "DEBUG_MSG", 135, "A dbg");   // local0·8 + Debug(7)
    check(localA.buf, "INFO_MSG", 134, "A inf");    // local0·8 + Info(6)

    var mw = check(localA.buf, "line end", 132, "A multi");
    if (mw[7] !== "multi line end") fail("CR/LF not sanitized: '" + mw[7] + "'");

    var me = check(localA.buf, "ESC_CHECK", 132, "A esc");
    if (me[6] !== '[meta category="a\\]b"]')
        fail("SD `]` not escaped: '" + me[6] + "'");

    // --- Backend B (LOCAL3): case-insensitive facility parse -> local3 (=19). ---
    check(localB.buf, "KEEP_WARN", 156, "B wrn");   // local3·8 + Warning(4)

    // --- Backend C (bogus): unknown token -> local0 fallback (=16). ---
    check(localC.buf, "FAC_BOGUS", 132, "C wrn");   // fallback local0·8 + Warning(4)

    console.log("LOGNET_SYSLOG_OK");
    exit(0);
}, 900);

setTimeout(function () { fail("timeout — no records received"); }, 4000);
