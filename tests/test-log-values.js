#!/usr/bin/env qorejs
// requires: network lognet
// What `Log` makes of the values a script gives it (review findings R12-20, R12-21, R12-23
// and R12-25): wrong ones are an error, none is left out, and remote text cannot steer the
// terminal.
var { NetworkBackend } = require("qore:lognet");
var failed = 0;
function check(what, got, want) {
    got = JSON.stringify(got); want = JSON.stringify(want);
    if (got !== want) { ++failed; console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want); }
}
function thrown(f) { try { f(); return "nothing"; } catch (e) { return e.name + ": " + e.message; } }
// The texts that `f` logs.
function logged(f) {
    var from = Log.history().length ? Log.history().slice(-1)[0].seq + 1 : 0;
    f();
    return Log.history(from).map(r => r.msg);
}
function net(settings) {
    var nb = new NetworkBackend();
    Object.assign(nb, { host: "127.0.0.1", port: 9 }, settings);
    return thrown(() => Log.addBackend(nb));
}
var log = Log.get("n"), cb = Log.callbackBackend(function () {});
Log.muteChain(true);

check("levels", [thrown(() => cb.setFilter("n", "wanr")), thrown(() => cb.setDefaultLevel("loud")),
                 thrown(() => cb.setFilter("n", "warning")), thrown(() => cb.setFilter("n", "off"))],
      ["TypeError: unknown level 'wanr' (dbg, inf, wrn, err or off)",
       "TypeError: unknown level 'loud' (dbg, inf, wrn, err or off)", "nothing", "nothing"]);
check("no function, no backend", [thrown(() => Log.callbackBackend(5)), thrown(() => Log.addBackend(new QTimer()))],
      ["TypeError: Log.callbackBackend: not a function", "TypeError: Log.addBackend: not a backend"]);
check("settings of a NetworkBackend",
      [net({ mode: "lisen" }), net({ format: "jsn" }), net({ transport: "sctp" }), net({ port: 70000 }),
       net({ mode: "listen", transport: "udp" }), net({ mode: "listen", host: "localhost" })],
      ["unknown mode 'lisen' (connect or listen)", "unknown format 'jsn' (line, json or syslog)",
       "unknown transport 'sctp' (tcp or udp)", "port 70000 is not in 1..65535",
       "mode listen needs transport tcp", "mode listen needs an IP address as host, not 'localhost'"]
      .map(s => "TypeError: Log.addBackend: " + s));

var missing;
check("undefined", logged(() => { log.inf("value", missing, "z"); log.inf(missing); log.inf("a", null); log.inf("b"); }),
      ["value undefined z", "undefined", "a null", "b"]);
check("a NUL character", logged(() => log.inf("x\0y ")), ["x\0y "]);
check("hexdump",
      logged(() => { log.hexdump("int8", new Int8Array([1, -1])); log.hexdump("num", 5); log.hexdump(null, missing);
                     log.hexdump("none", []); log.hexdump("w", "A", "warning"); }).map(m => m.split("\n").slice(0, 2)),
      [["int8", "00000000  01 ff                                            |..|"], ["num", "(no bytes: 5)"],
       ["(no bytes: undefined)"], ["none", "(0 bytes)"],
       ["w", "00000000  41                                               |A|"]]);
check("level of a hexdump", [Log.history().slice(-1)[0].level, thrown(() => log.hexdump("w", "A", "loud"))],
      ["wrn", "TypeError: hexdump: unknown level 'loud' (dbg, inf, wrn or err)"]);
check("a remote text", logged(() => Log.inject({ level: "wrn", category: "dev", msg: "\x1b]0;title\x07\ta\nb\x9b2J" })),
      ["?]0;title?\ta\nb?2J"]);
Log.muteChain(false);

// Rules: the last one that matches wins. They used to come in a random order.
for (var i = 0; i < 10; ++i) {
    Log.setRules("r" + i + ".*.debug=false");
    Log.setRules("r" + i + ".on.debug=true");
}
Log.muteChain(true);
check("order of the rules",
      logged(() => { for (var i = 0; i < 10; ++i) { Log.get("r" + i + ".on").dbg("on"); Log.get("r" + i + ".off").dbg("off"); } }),
      Array(10).fill("on"));

// A callback is not called for what it logs, but another one is.
var one = 0, two = 0;
var a = Log.callbackBackend(function (r) { if (r.category === "cb") { ++one; Log.get("cb").inf("from one"); } });
var b = Log.callbackBackend(function (r) { if (r.category === "cb") { ++two; Log.get("cb").inf("from two"); } });
Log.addBackend(a); Log.addBackend(b);
Log.get("cb").inf("start");
// It may remove itself, and that is the last call.
var last = 0, c = Log.callbackBackend(function () { ++last; Log.removeBackend(c); });
Log.addBackend(c);
Log.get("other").inf("1"); Log.get("other").inf("2");
setTimeout(function () {
    Log.muteChain(false);
    check("callbacks that log", [one, two], [2, 2]);
    check("a callback that removes itself", last, 1);
    if (!failed) print("OK");
    exit(failed ? 1 : 0);
}, 100);
