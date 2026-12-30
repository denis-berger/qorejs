// For rtt-tui-check.js and rtt-modal-check.js: two QTcpServers as the channels of `rtt server` of
// openocd, and what a Zephyr device would print, in colour.
//
// say() writes to /dev/stdout as a file, since the region has the console. fail() throws after
// exit(1): the process ends later (quirk #7), and what follows would still report a success.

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
