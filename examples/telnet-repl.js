#!/usr/bin/env qorejs
// A line-oriented REPL reachable over telnet / nc. Reuses the runtime's shared
// `repl` core — the same engine that powers `qorejs -i` — so every connected
// client drives ONE engine: top-level `var`s and function decls are shared
// across connections (and with the server's own globals).
//
//   qorejs examples/telnet-repl.js [port]   # port omitted → ephemeral (printed)
//   telnet 127.0.0.1 <port>                 # then type JS; `.exit` closes
//
// SECURITY: this is remote code execution by design — plaintext, no auth. It
// binds 127.0.0.1 only. Don't expose it on an untrusted network; tunnel over
// SSH if you need remote reach.
//
// Caveat: synchronous results AND synchronous console.log/print output echo
// back over the socket — repl.evaluateLogged() captures Qt messages emitted
// during the eval and forwards them to the issuing client. Only output from
// LATER async settlement (Promise/timer callbacks that fire after the line
// returns) still goes to the SERVER's stdout, since it can't be attributed to
// a connection. For interactively poking at a box this is usually fine.
//
// Line-at-a-time (no multi-line brace balancing) — a deliberate minimal demo,
// matching examples/sqlite-repl.js's stance.

var { QTcpServer } = require('qore:network');

var port = parseInt(argv[1]) || 0;            // 0 → kernel-chosen ephemeral

var server = new QTcpServer();
server.newConnection.connect(function () {
    var client = server.nextPendingConnection();
    client.write("qorejs telnet REPL — JS, one line at a time; .exit to close\n> ");
    var pending = "";
    client.readyRead.connect(function () {
        pending += client.readAll().toString();
        var nl;
        while ((nl = pending.indexOf("\n")) >= 0) {
            var line = pending.slice(0, nl).replace(/\r$/, "");   // strip telnet CR
            pending = pending.slice(nl + 1);
            if (line.trim() === ".exit") {
                client.write("bye\n");
                client.disconnectFromHost();
                return;
            }
            // Shared core → { result, log }. `log` is console.log/print output
            // captured during the eval (forwarded here, not to server stdout);
            // `result` is the value ("2" / "Uncaught …" / "" / "Promise …").
            var r = repl.evaluateLogged(line);
            if (r.log !== "")
                client.write(r.log);
            if (r.result !== "")
                client.write(r.result + "\n");
            client.write("> ");
        }
    });
    client.disconnected.connect(function () { client.close(); });
});

if (!server.listen("127.0.0.1", port)) {
    console.error("listen failed:", server.errorString());
    exit(1);
}
console.log("telnet-repl listening on 127.0.0.1:" + server.serverPort());
