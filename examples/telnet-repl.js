#!/usr/bin/env qorejs
// A line-oriented REPL reachable over telnet / nc. Every connection gets its own
// `Session` — an isolated QQmlEngine on this same thread and tracker — so
// top-level `var`s and function decls are PRIVATE to a connection and invisible
// to the server's own globals. The evaluation core is the same `repl` logic that
// powers `qorejs -i`, reached through the session's forwarders.
//
//   qorejs examples/telnet-repl.js [port]   # port omitted → ephemeral (printed)
//   telnet 127.0.0.1 <port>                 # then type JS; `.exit` closes
//
// SECURITY: this is remote code execution by design — plaintext, no auth. It
// binds 127.0.0.1 only. Don't expose it on an untrusted network; tunnel over
// SSH if you need remote reach.
//
// A session has no `exit` global, so a client cannot kill the server; `.exit`
// closes its own connection and destroys its engine.
//
// Caveat: synchronous results AND synchronous console.log/print output echo
// back over the socket — evaluateLogged() captures Qt messages emitted
// during the eval and forwards them to the issuing client. Only output from
// LATER async settlement (Promise/timer callbacks that fire after the line
// returns) still goes to the SERVER's stdout, since it can't be attributed to
// a connection. For interactively poking at a box this is usually fine.
//
// Line-at-a-time (no multi-line brace balancing) — a deliberate minimal demo,
// matching examples/sqlite-repl.js's stance. TAB completes: it extends the
// common prefix inline (re-echoing the line) or lists candidates / call-site
// signatures below it, over the same complete/signature core as `qorejs -i`'s
// Tui front-end, scoped to the connection's own session.

var { QTcpServer } = require('qore:network');

var port = parseInt(argv[1]) || 0;            // 0 → kernel-chosen ephemeral

var server = new QTcpServer();
var live = [];       // a Session is GC-owned: hold a reference while it lives

server.newConnection.connect(function () {
    var client = server.nextPendingConnection();

    var sess = new Session();
    if (!sess.valid) {                       // live-session cap
        client.write("busy: " + sess.errorString + "\n");
        client.disconnectFromHost();
        return;
    }
    live.push(sess);
    function bye() {
        var i = live.indexOf(sess);
        if (i >= 0) { live.splice(i, 1); sess.destroy(); }
    }

    client.write("qorejs telnet REPL — JS, one line at a time; .exit to close\n> ");
    var pending = "";
    client.readyRead.connect(function () {
        pending += client.readAll().toString();

        // TAB completion — handle before newline splitting so '\t' never becomes
        // part of a line. Same core (complete/signature) as the
        // Tui front-end; telnet gives no line-editing seam, so we re-echo the
        // line after extending the common prefix, or list candidates/signatures
        // below it when ambiguous. Cursor is always at the line end (no editing).
        var tabAt;
        while ((tabAt = pending.indexOf("\t")) >= 0) {
            var nlBefore = pending.lastIndexOf("\n", tabAt - 1);
            var lineStart = nlBefore + 1;
            var line = pending.slice(lineStart, tabAt);
            pending = pending.slice(0, tabAt) + pending.slice(tabAt + 1);   // drop '\t'

            var c = sess.complete(line, line.length);
            if (c.candidates.length === 0) {
                var s = sess.signature(line, line.length);
                if (s.signatures.length > 0)
                    client.write("\r\n" + s.signatures.join("\r\n") + "\r\n> " + line);
            } else if (c.common.length > c.prefix.length) {
                // Unique, or a shared prefix longer than typed → complete inline
                // (update the buffer so Enter evaluates the completed form).
                var done = line.slice(0, c.start) + c.common;
                pending = pending.slice(0, lineStart) + done + pending.slice(tabAt);
                // \r rewrites the line from col 0; \x1b[K clears to EOL so no
                // stale cells remain when the client local-echoed the TAB (many
                // terminals expand it to the next tab stop, past the completed
                // text) or when a completion ever shortens the line.
                client.write("\r> " + done + "\x1b[K");
            } else {
                client.write("\r\n" + c.candidates.join("   ") + "\r\n> " + line);
            }
        }

        var nl;
        while ((nl = pending.indexOf("\n")) >= 0) {
            var line = pending.slice(0, nl).replace(/\r$/, "");   // strip telnet CR
            pending = pending.slice(nl + 1);
            if (line.trim() === ".exit") {
                client.write("bye\n");
                bye();
                client.disconnectFromHost();
                return;
            }
            // Session's own core → { result, log }. `log` is console.log/print output
            // captured during the eval (forwarded here, not to server stdout);
            // `result` is the value ("2" / "Uncaught …" / "" / "Promise …").
            var r = sess.evaluateLogged(line);
            if (r.log !== "")
                client.write(r.log);
            if (r.result !== "")
                client.write(r.result + "\n");
            client.write("> ");
        }
    });
    client.disconnected.connect(function () { bye(); client.close(); });
});

if (!server.listen("127.0.0.1", port)) {
    console.error("listen failed:", server.errorString());
    exit(1);
}
console.log("telnet-repl listening on 127.0.0.1:" + server.serverPort());
