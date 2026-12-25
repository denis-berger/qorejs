import QtQml
import Tui
import Qore            // Sys.getenv — the host-portable singletons
import Log             // the device log channel lands in THIS process's ring
import Qore.Network    // TcpSocket {} — the lean tcp:// transport
import Qore.HttpServer // WebSocket {} — the default ws:// transport

// qorejs `--remote-ui [ws://|wss://|tcp://]host:port` client — embedded
// (qrc:/qorejs/remote-client.qml), driven by runRemoteUi() in remote-mode.cpp.
// Connects to a remote Tui host (`qorejs --serve app.qml`), sends the §7.1
// control handshake (local cols/rows + tier), renders the remote's ANSI to THIS
// terminal verbatim, and forwards local keystrokes back as framed control
// messages — so a human drives the remote Screen from here. (The interactive
// half of the remote seam; see serve-host.js for the server.)
//
// TWO transports, one framing. The §7.1 frames are byte-identical on both; on
// the default ws transport they simply travel inside BINARY messages, which
// leaves TEXT messages free as the control channel (the device log stream).
// A tcp:// peer has no control channel by construction.
//
// LocalTerminal owns the raw termios + alt-screen + crash-safe restore; the
// remote's own ?1049h/?1049l are then redundant. SIGWINCH resizes the remote
// in-band. Ctrl-C is forwarded as a keystroke (not a local signal) — press the
// remote's quit key (typically q) or close the window to quit cleanly.
//
// argv[1] = the address token, verbatim from the command line.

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

    // Send one §7.1 frame over whichever transport is live.
    function sendFrame(type, payload) {
        var f = term.frame(type, payload)
        if (scheme === "tcp") tcp.write(f); else ws.send(f)
    }

    Component.onCompleted: {
        var token = (argv.length > 1) ? argv[1] : ""
        // An explicit scheme wins; without one a TLS knob means wss, as for
        // --remote-state — a plain link would go around the configured trust
        // and carry the tokens in clear text.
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

        // This process is about to own an alt-screen, so nothing may reach
        // stderr behind the rendering. Records still reach the ring and any
        // backend; a file backend is how a human reads them.
        var logFile = Sys.getenv("QOREJS_REMOTE_LOG_FILE")
        if (Sys.getenv("QOREJS_REMOTE_LOG") || logFile) {
            Log.muteChain(true)
            if (logFile) {
                root.logSink = Log.fileBackend(logFile)
                Log.addBackend(root.logSink)
            }
        }

        // local keystrokes -> framed KEYS (binary-safe via term.frame)
        term.input.connect(function (b) { root.sendFrame(0x01, b) })
        // SIGWINCH -> framed RESIZE
        term.resized.connect(function (c, r) {
            root.sendFrame(0x02, JSON.stringify({ cols: c, rows: r }))
        })

        if (scheme === "tcp") {
            // remote ANSI -> local terminal, verbatim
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
            // Credential + TLS trust: a token rides a handshake header, never
            // the URL (a URL lands in logs). Same knobs as the state seam.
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

    // handshake on connect: advertise local size + caps
    function onLink() {
        root.connected = true
        // Per-peer authorization (§6): identify to the host BEFORE the §7.1
        // binary handshake. The credential rides the application channel, not
        // the upgrade verdict — a non-authz host ignores the frame. ws only
        // (tcp:// carries no identity channel).
        //
        // Sending the handshake immediately behind hello, without waiting for
        // `welcome`, is safe but NOT because anything buffers it: the host's
        // WebSocketDevice starts consuming binary only when the session is
        // created. It works because QWebSocket delivers messages in order and
        // the host creates the session synchronously inside its hello handler
        // (see serveNow() in serve-host.js) — that ordering is the contract.
        if (scheme !== "tcp")
            ws.send(JSON.stringify({ t: "hello",
                                     token: Sys.getenv("QOREJS_REMOTE_PRINCIPAL_TOKEN") ||
                                            Sys.getenv("QOREJS_REMOTE_TOKEN") || "",
                                     proto: 1 }))
        sendFrame(0x03, JSON.stringify({ cols: term.cols(), rows: term.rows(),
                                         tier: "truecolor" }))
        // Subscribe to the device's log channel (the host must have been started
        // with QOREJS_SERVE_LOG=1). Filtering happens at the DEVICE, so a muted
        // channel costs no bandwidth.
        var level = Sys.getenv("QOREJS_REMOTE_LOG")
        if (level && scheme !== "tcp")
            ws.send(JSON.stringify({ t: "logfilter", "default": level }))
    }

    // remote gone (its Screen tore down, or the host exited) -> restore + quit.
    // A refusal arrives as a TEXT frame and is IMMEDIATELY followed by a close,
    // so this runs after onControl's Qt.exit(1). Qt.exit is NOT sticky (unlike
    // the qorejs exit() global, quirk #6) — last call wins — so a clean-exit
    // code here would erase the failure the user needs to see.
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
            // §6 identity confirmed (principal/role arrived). The renderer needs
            // nothing from it; a refusal arrives as {t:"error"} above instead.
        } else if (f.t === "log" && f.rec) {
            // A record from the OTHER process enters this one's dispatch plane
            // under a `dev.` prefix, so `dev.*` addresses the whole remote half.
            // It must NOT chain to stderr: this process owns an alt-screen, and
            // a stray line corrupts the remote's rendering. QOREJS_REMOTE_LOG_FILE
            // is how the records become readable.
            Log.inject({ level: f.rec.level, category: root.logPrefix + f.rec.category,
                         file: f.rec.file, line: f.rec.line, time: f.rec.time,
                         msg: f.rec.msg })
        }
    }

    property string logPrefix: Sys.getenv("QOREJS_REMOTE_LOG_PREFIX") || "dev."
    // Holds the file backend (if any) for process lifetime.
    property QtObject logSink: null

    // Fail fast if the host isn't reachable (avoid hanging in raw mode). Same
    // knob as the state seam's client: a TLS handshake to a slow embedded target
    // can outrun a fixed 3 s and report "could not connect" for a link that was
    // merely still coming up.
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
