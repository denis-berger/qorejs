// Shared fake-`rtt server` scaffolding for the headless RTT checks
// (rtt-tui-check.js, rtt-modal-check.js): two local QTcpServers standing in
// for openocd's per-channel `rtt server` pipes, the canned Zephyr ANSI
// fixtures the panes must render, and the verdict plumbing.
//
// say() routes the verdict through a QFile on /dev/stdout: under the buffer
// tty the region owns stdout formatting, and a fullscreen fixture may mute the
// console chain. fail() THROWS after latching exit(1) — exit() is DEFERRED
// (V4 quirk #7), so a fail that merely returns lets the rest of the callback
// and every later timer keep running and print a false green (the shell grep
// reads success that never happened).

function say(m) {
    var f = new QFile("/dev/stdout");
    f.open(QIODevice.WriteOnly);
    f.write(m + "\n");
    f.close();
}

function fail(m) {
    say("FAIL: " + m);
    exit(1);
    throw new Error(m);   // unwind: quirk #7 makes the exit alone insufficient
}

// A Zephyr-shaped shell prompt / log record, ANSI-coloured exactly as
// CONFIG_LOG_BACKEND_SHOW_COLOR emits them — the panes must render, not strip.
var SHELL_PROMPT = "\x1b[32muart:~$ \x1b[0m";
var LOG_RECORD = "\x1b[1;31m[00:00:01.234,000] <err> main: sensor fault 42\x1b[0m\n";

// Server pair + connected peers. The channel numbers/ports are the caller's
// business; this only provides the pipes (null peers until the device side
// connects — poll st.shellPeer/st.logPeer from a timer).
function makeFeed() {
    var { QTcpServer } = require("qore:network");
    var st = { shellSrv: new QTcpServer(), logSrv: new QTcpServer(),
               shellPeer: null, logPeer: null };
    if (!st.shellSrv.listen("127.0.0.1", 0) || !st.logSrv.listen("127.0.0.1", 0))
        return null;
    st.shellSrv.newConnection.connect(function () {
        st.shellPeer = st.shellSrv.nextPendingConnection();
    });
    st.logSrv.newConnection.connect(function () {
        st.logPeer = st.logSrv.nextPendingConnection();
    });
    return st;
}

// The `tui ...` option tail every dispatch needs against a feed — the same
// tokens a user on a TCP bench types.
function tcpOptions(st) {
    return " transport=tcp host=127.0.0.1 shell-channel=0 log-channel=1" +
           " shell-port=" + st.shellSrv.serverPort() +
           " log-port=" + st.logSrv.serverPort();
}

module.exports = { say: say, fail: fail, makeFeed: makeFeed,
                   SHELL_PROMPT: SHELL_PROMPT, LOG_RECORD: LOG_RECORD,
                   tcpOptions: tcpOptions };
