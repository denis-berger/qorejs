#!/usr/bin/env qorejs
// requires: jlink
// Test the Qore.JLink skeleton (plans/done/022-rtt-terminal.md rung 0): the require door,
// enum passthrough, and — the point of this file — that a MISSING libjlinkarm.so
// is a graceful runtime fact and never a throw (design §D4).
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Pin the library search at a path that cannot exist, BEFORE anything triggers a
// load. This machine may well have a real /opt/SEGGER install, and an explicit
// path is authoritative precisely so this test can't fall through to it and pass
// for the wrong reason.
Sys.setenv("QOREJS_JLINK_LIB", "/nonexistent/libjlinkarm.so");

const { RttSession } = require("qore:jlink");
assert(typeof RttSession === "function", "RttSession is a constructor");

// --- enum passthrough via newQMetaObject (quirk #1) --------------------------
assert(RttSession.Auto === 0, "Transport.Auto");
assert(RttSession.JLink === 1, "Transport.JLink");
assert(RttSession.Tcp === 2, "Transport.Tcp");
assert(RttSession.JTAG === 0, "Interface.JTAG");
assert(RttSession.SWD === 1, "Interface.SWD matches TIF_Select(1)");

// --- construction never throws, even with no library -------------------------
const s = new RttSession();
assert(s.jlinkAvailable() === false, "jlinkAvailable is false with a bogus path");
assert(s.jlinkLibraryPath() === "", "jlinkLibraryPath is empty when unavailable");
assert(s.jlinkVersion() === "", "jlinkVersion is empty when unavailable");
assert(s.connected === false, "a fresh session is not connected");

// --- open() reports, never throws --------------------------------------------
assert(s.open({ transport: "jlink", device: "NRF52840_XXAA" }) === false,
       "jlink open fails without the library");
assert(s.errorString.length > 0, "a failed open sets errorString");
assert(s.errorString.indexOf("/nonexistent") >= 0,
       "errorString names the path that was tried, got: " + s.errorString);

// An empty option map under 'auto' finds neither transport.
assert(s.open({}) === false, "open({}) fails");
assert(s.open({ transport: "nonsense" }) === false, "unknown transport fails");
assert(s.errorString.indexOf("nonsense") >= 0, "unknown transport is named");

// 'tcp' without ports is a validation failure, not a connect attempt.
assert(s.open({ transport: "tcp" }) === false, "tcp without ports fails");
assert(s.errorString.indexOf("ports") >= 0, "the missing 'ports' key is named");

// 'jlink' without a device, reported as itself once the library question is
// settled — here the library is missing, so that wins; assert we still get a
// clean false rather than a throw.
assert(s.open({ transport: "jlink" }) === false, "jlink without device fails");

// --- pollInterval clamps to [1, 1000] ----------------------------------------
s.pollInterval = 0;
assert(s.pollInterval === 1, "pollInterval clamps up to 1");
s.pollInterval = 99999;
assert(s.pollInterval === 1000, "pollInterval clamps down to 1000");
s.pollInterval = 25;
assert(s.pollInterval === 25, "pollInterval accepts an in-range value");

// --- close() is idempotent on a session that never opened --------------------
s.close();
s.close();

console.log("test-jlink: all pass");
exit(0);
