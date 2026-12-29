import QtQml
import Tui
import Qore            // Sys.getenv — the host-portable singletons
import Log             // the device log channel lands in THIS process's ring
import Qore.Network    // TcpSocket {} — the lean tcp:// transport
import Qore.HttpServer // WebSocket {} — the default ws:// transport

// The `--remote-ui` client: shows the Screen of a `--serve` host in this terminal, and sends keys
// and size back in the frames of plans/011-tui-terminal-abstraction.md §7.1. Started by runRemoteUi()
// in remote-mode.cpp; argv[1] is the address. Ctrl+C is a key for the remote side like any other.

QtObject {
    id: root
    property LocalTerminal term: LocalTerminal {}
    property TcpSocket tcp: TcpSocket {}
    property WebSocket ws: WebSocket {}
    property bool connected: false
    property bool failed: false      // a nonzero exit is already decided

    property string scheme: "ws"
    property string host: ""
    property int port: 0

    // One frame, over the transport in use.
    function sendFrame(type, payload) {
        var f = term.frame(type, payload)
        if (scheme === "tcp") tcp.write(f); else ws.send(f)
    }

    Component.onCompleted: {
        var token = (argv.length > 1) ? argv[1] : ""
        // As with --remote-state a TLS setting means wss: ws would carry the tokens in clear text.
        var ca = Sys.getenv("QOREJS_TLS_CA")
        var insecure = Sys.getenv("QOREJS_TLS_INSECURE") === "1"
        var m = /^(ws|wss|tcp):\/\/(.*)$/.exec(token)
        if (m) { root.scheme = m[1]; token = m[2] }
        else if (ca || insecure) root.scheme = "wss"
        var colon = token.lastIndexOf(":")
        if (colon < 0) {
            console.error("qorejs: --remote-ui expects host:port (got '" + token + "')")
            Qt.exit(1); return       // Qt.exit is deferred (quirk #7) — stop here
        }
        root.host = token.slice(0, colon)
        root.port = parseInt(token.slice(colon + 1))
        if (!root.port) {
            console.error("usage: qorejs --remote-ui [ws://|wss://|tcp://]<host:port>")
            Qt.exit(1); return
        }
        if (!term.isInteractive()) {
            console.error("not a tty — run this in a real terminal")
            Qt.exit(1); return
        }

        // The terminal belongs to the remote screen, so nothing may go to stderr. To be read, the
        // records go into a file.
        var logFile = Sys.getenv("QOREJS_REMOTE_LOG_FILE")
        if (Sys.getenv("QOREJS_REMOTE_LOG") || logFile) {
            Log.muteChain(true)
            if (logFile) {
                root.logSink = Log.fileBackend(logFile)
                Log.addBackend(root.logSink)
            }
        }

        term.input.connect(function (b) { root.sendFrame(0x01, b) })
        term.resized.connect(function (c, r) {
            root.sendFrame(0x02, JSON.stringify({ cols: c, rows: r }))
        })

        if (scheme === "tcp") {
            tcp.readyRead.connect(function () { term.write(tcp.readAll()) })
            tcp.connected.connect(root.onLink)
            tcp.disconnected.connect(root.onGone)
            term.start()
            tcp.connectToHost(host.replace(/^\[(.*)\]$/, "$1"), port)   // no [] here
        } else {
            // BINARY = tty bytes; TEXT = control channel (log frames, errors).
            ws.binaryMessage.connect(function (b) { term.write(b) })
            ws.message.connect(root.onControl)
            ws.connected.connect(root.onLink)
            ws.closed.connect(root.onGone)
            ws.error.connect(function (reason) {
                term.stop()
                root.failed = true
                console.error("connection failed: " + reason)
                Qt.exit(1)
            })
            // In a header, never in the URL, which lands in logs.
            var opts = {}
            var bearer = Sys.getenv("QOREJS_REMOTE_TOKEN")
            if (bearer) opts.headers = { "Authorization": "Bearer " + bearer }
            if (insecure) opts.insecure = true
            if (ca) opts.caFile = ca
            ws.sslErrors.connect(function (errs) {
                console.error("TLS: " + errs.join("; "))
            })

            term.start()                          // grab the local terminal (raw + alt-screen)
            ws.open(scheme + "://" + host + ":" + port + "/screen", opts)
        }
        connectWatchdog.start()
    }

    function onLink() {
        root.connected = true
        // Before the handshake of the terminal, which may follow at once: the host makes the session
        // while it handles the hello (serveNow() in serve-host.js). tcp:// has no hello.
        if (scheme !== "tcp")
            ws.send(JSON.stringify({ t: "hello",
                                     token: Sys.getenv("QOREJS_REMOTE_PRINCIPAL_TOKEN") ||
                                            Sys.getenv("QOREJS_REMOTE_TOKEN") || "",
                                     proto: 1 }))
        sendFrame(0x03, JSON.stringify({ cols: term.cols(), rows: term.rows(),
                                         tier: "truecolor" }))
        // The host has to run with QOREJS_SERVE_LOG=1. It does the filtering.
        var level = Sys.getenv("QOREJS_REMOTE_LOG")
        if (level && scheme !== "tcp")
            ws.send(JSON.stringify({ t: "logfilter", "default": level }))
    }

    // Right behind a refusal, which is a text frame, comes the close. With Qt.exit() the last code
    // counts, not the first as with exit(): a 0 from here would hide the failure.
    function onGone() {
        term.stop()
        if (root.failed) return             // exit code already chosen
        console.error("\ndisconnected — terminal restored")
        Qt.exit(root.connected ? 0 : 1)     // never connected == connect failure
    }

    // Text frames from the host: refusals, and the device's log records.
    function onControl(text) {
        var f
        try { f = JSON.parse(text) } catch (e) { return }
        if (!f) return
        if (f.t === "error") {
            term.stop()
            root.failed = true
            console.error("refused by host: " + f.msg)
            Qt.exit(1)
        } else if (f.t === "welcome") {
            // Nothing to do.
        } else if (f.t === "log" && f.rec) {
            // Not to stderr: the terminal belongs to the remote screen.
            Log.inject({ level: f.rec.level, category: root.logPrefix + f.rec.category,
                         file: f.rec.file, line: f.rec.line, time: f.rec.time,
                         msg: f.rec.msg })
        }
    }

    property string logPrefix: Sys.getenv("QOREJS_REMOTE_LOG_PREFIX") || "dev."
    // Held, or it would be collected.
    property QtObject logSink: null

    // So as not to hang in raw mode. A TLS handshake with a slow device can take more than 3 s.
    property int connectTimeout: parseInt(Sys.getenv("QOREJS_CONNECT_TIMEOUT") || "3000") || 3000
    property Timer connectWatchdog: Timer {
        interval: root.connectTimeout; repeat: false
        onTriggered: {
            if (!root.connected) {
                term.stop()
                root.failed = true
                console.error("could not connect to " + root.host + ":" + root.port)
                Qt.exit(1)
            }
        }
    }
}
