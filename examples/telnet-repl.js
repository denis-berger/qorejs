#!/usr/bin/env qorejs
// JavaScript over telnet or nc. Every connection gets a `Session`, an engine of its own: its variables
// are private, and it has no exit() for the server.
//
//   qorejs examples/telnet-repl.js [port]   # default: a free one, printed
//   telnet 127.0.0.1 <port>                 # `.exit` closes
//
// SECURITY: whoever connects can run anything. No password, no encryption, so 127.0.0.1 only;
// from elsewhere through SSH.
//
// A line at a time. What it prints goes to the client as long as the line runs; what a timer or a
// promise prints later goes to stdout of the server. TAB completes as in `qorejs -i`.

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

        // First, so that the '\t' never gets into a line. The cursor is always at the end.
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
                // One, or more in common than typed. In the buffer as well, for Enter.
                var done = line.slice(0, c.start) + c.common;
                pending = pending.slice(0, lineStart) + done + pending.slice(tabAt);
                // The line again from its start, and nothing behind it: many terminals have
                // echoed the TAB.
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
            // `log` is what the line printed, `result` its value ("2", "Uncaught ...", "Promise ...").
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
