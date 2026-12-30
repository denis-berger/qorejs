#!/usr/bin/env qorejs
// rtt: SEGGER RTT, a console through the debug probe, as a hierarchical CLI
// (plans/023-rtt-cli.md). Zephyr has its shell on channel 0 and its log on channel 1.
//
//   probe   is anything attached, is the library there, is it free?
//   tap     what is on the wire, byte for byte?
//   exec    what does the device answer to one command?
//   tui     the interactive terminal (rtt-tui.qml, or RttShell.qml over the shell's prompt)
//
// The arguments are one line of lib/cli.js, the same as at the prompt: `field=value`, no `--flag`.
//
//   qorejs examples/rtt-cli.js probe device=NRF52840_XXAA
//   qorejs examples/rtt-cli.js tap channel=1 file=cap.bin seconds=5
//   qorejs examples/rtt-cli.js exec kernel version
//   qorejs examples/rtt-cli.js                 # no args: the shell (?/Tab)
//
// The settings are in /session, their defaults in $QOREJS_RTT_<FIELD> (QOREJS_RTT_SHELL_PORT).
// `export` and `import file=<path>` keep them.
//
// Over TCP, without SEGGER software:
//   openocd -f interface/jlink.cfg -f target/nrf52.cfg
//   > rtt setup 0x20000000 0x40000 "SEGGER RTT"
//   > rtt start
//   > rtt server start 9090 0
//   > rtt server start 9091 1
//   qorejs examples/rtt-cli.js probe transport=tcp

var cli = require("../lib/cli");

function envDefault(field, fallback) {
    var key = "QOREJS_RTT_" + field.replace(/-/g, "_").toUpperCase();
    var v = (typeof Sys !== "undefined") ? Sys.getenv(key, "") : "";
    return v !== "" ? v : fallback;
}

function envInt(field, fallback) {
    var n = parseInt(envDefault(field, String(fallback)), 10);
    return isNaN(n) ? fallback : n;
}

// The names are the options every verb takes.
var SESSION_SCHEMA = {
    transport:      { type: "enum", values: ["jlink", "tcp"],
                      default: envDefault("transport", "jlink") },
    host:           { type: "string", default: envDefault("host", "127.0.0.1") },
    "shell-port":   { type: "int", default: envInt("shell-port", 9090) },
    "log-port":     { type: "int", default: envInt("log-port", 9091) },
    device:         { type: "string", default: envDefault("device", "") },
    interface:      { type: "enum", values: ["swd", "jtag"],
                      default: envDefault("interface", "swd") },
    speed:          { type: "int", default: envInt("speed", 4000) },
    "shell-channel": { type: "int", default: envInt("shell-channel", 0) },
    "log-channel":  { type: "int", default: envInt("log-channel", 1) },
    "library-path": { type: "string", default: envDefault("library-path", "") },
    "line-ending":  { type: "enum", values: ["lf", "crlf"],
                      default: envDefault("line-ending", "lf") },
    "poll-interval": { type: "int", default: envInt("poll-interval", 10) }
};

function defaultConfig() {
    var row = {};
    var keys = Object.keys(SESSION_SCHEMA);
    for (var i = 0; i < keys.length; i++) row[keys[i]] = SESSION_SCHEMA[keys[i]].default;
    return row;
}

// --- Hosts ------------------------------------------------------------------
// A verb returns at once, while `tap` and `exec` go on in signal handlers: they write to
// host.out() and say host.finish() at the end.

// One command: writes to stdout and ends the process. hold() keeps the event loop, with a
// timer that does nothing.
function oneShotHost() {
    var pin = null;
    var done = false;
    return {
        modal: false,
        out: function (text) { console.log(text); },
        err: function (text) { console.error(text); },
        hold: function () {
            if (!pin && typeof setInterval === "function")
                pin = setInterval(function () {}, 0x7fffffff);
        },
        holding: function () { return pin !== null; },
        finish: function (code) {
            if (done) return;
            done = true;
            exit(code || 0);
        }
    };
}

// The shell: writes above the prompt, and nothing ends the process.
function modalHost(regionRef) {
    return {
        modal: true,
        out: function (text) {
            var r = regionRef.region;
            if (r) {
                var lines = String(text).replace(/\n$/, "").split("\n");
                for (var i = 0; i < lines.length; i++) r.log(lines[i]);
            } else {
                console.log(text);
            }
        },
        err: function (text) { this.out(text); },
        hold: function () {},
        holding: function () { return false; },
        finish: function () {}
    };
}

// --- Session ----------------------------------------------------------------

function ansiStrip(s) {
    // CSI, OSC up to BEL or ST, and escapes of two characters.
    return String(s)
        .replace(/\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)/g, "")
        .replace(/\x1b\[[0-9;?]*[ -\/]*[@-~]/g, "")
        .replace(/\x1b[@-Z\\-_]/g, "");
}

function makeRtt(host) {
    var rtt = require("qore:jlink");
    var session = new rtt.RttSession();

    // An error may come at any time: to where the verb writes, not to stderr behind the UI.
    session.error.connect(function (msg) { host.err("rtt: " + msg); });

    // { opts } for open(), or { error }.
    function openOptions(cfg) {
        var common = { pollInterval: cfg["poll-interval"] };
        if (cfg.transport === "tcp") {
            var ports = {};
            ports[cfg["shell-channel"]] = cfg["shell-port"];
            // One rtt server for each channel.
            if (cfg["log-channel"] !== cfg["shell-channel"])
                ports[cfg["log-channel"]] = cfg["log-port"];
            return { opts: Object.assign(common, {
                transport: "tcp", host: cfg.host, ports: ports
            }) };
        }
        if (!cfg.device)
            return { error: "the jlink transport needs device=<name> " +
                            "(or use transport=tcp with openocd)" };
        var o = Object.assign(common, {
            transport: "jlink",
            device: cfg.device,
            interface: cfg.interface,
            speed: cfg.speed
        });
        if (cfg["library-path"]) o.libraryPath = cfg["library-path"];
        return { opts: o };
    }

    // open() has the result when it returns, for both transports; only the signal comes later.
    function ensureOpen(cfg) {
        if (session.connected) return { ok: true };
        var built = openOptions(cfg);
        if (built.error) return { ok: false, msg: built.error };
        session.lineEnding = (cfg["line-ending"] === "crlf") ? "\r\n" : "\n";
        if (!session.open(built.opts))
            return { ok: false, msg: session.errorString || "open failed" };
        return { ok: true };
    }

    // An openocd `rtt server` writes to the channel it reads.
    function shellChannel(cfg) {
        var n = cfg["shell-channel"];
        var ch = session.channel(n, n);
        if (!ch.name) ch.name = "shell";
        return ch;
    }

    function logChannel(cfg) {
        var ch = session.channel(cfg["log-channel"]);
        if (!ch.name) ch.name = "log";
        return ch;
    }

    return {
        module: rtt,
        session: session,
        ensureOpen: ensureOpen,
        shellChannel: shellChannel,
        logChannel: logChannel
    };
}

// --- Tree -------------------------------------------------------------------

function keyValueTable(pairs) {
    var w = 0;
    for (var i = 0; i < pairs.length; i++)
        if (pairs[i][0].length > w) w = pairs[i][0].length;
    var lines = [];
    for (var j = 0; j < pairs.length; j++) {
        var k = pairs[j][0];
        lines.push(k + " ".repeat(w - k.length) + "  " + String(pairs[j][1]));
    }
    return lines.join("\n");
}

// build(host) -> { core, rtt }, for tests/test-rtt-cli.js as well.
function build(host) {
    var r = makeRtt(host);
    var core = null;   // set below; the verbs close over it

    // cli.array copies its input: the row of the backend is the one that `set` changes.
    function config() {
        var items = core.node("/session").backend.list();
        return items.length ? items[0] : defaultConfig();
    }

    // /session with the field=value of one command over it. `own` are the options of the verb
    // itself; what is in neither is refused, since `chanel=1` would do something else.
    function configWith(opts, own) {
        var cfg = Object.assign({}, config());
        var params = (opts && opts.params) || {};
        var keys = Object.keys(params);
        for (var i = 0; i < keys.length; i++) {
            var k = keys[i];
            var field = SESSION_SCHEMA[k];
            if (!field) {
                if (own && own.indexOf(k) >= 0) continue;
                return { error: "unknown option '" + k + "' (try: <verb> ?)" };
            }
            var v = params[k];
            if (field.type === "int") {
                var n = parseInt(v, 10);
                if (isNaN(n)) return { error: "'" + v + "' is not an int for " + k };
                cfg[k] = n;
            } else if (field.type === "enum" && field.values.indexOf(v) === -1) {
                return { error: "'" + v + "' not in {" + field.values.join(", ") + "} for " + k };
            } else {
                cfg[k] = v;
            }
        }
        return { cfg: cfg, params: params };
    }

    // --- probe --------------------------------------------------------------
    function probeVerb(node, opts) {
        var c = configWith(opts, []);
        if (c.error) return { ok: false, errors: [{ msg: c.error }] };
        var s = r.session;
        // Before anything asks for the library: the first load in a process is the one that
        // counts, and jlinkAvailable() would load the default instead of `library-path`. With a
        // path that does not work, only the row `error` tells about it.
        var res = r.ensureOpen(c.cfg);
        var rows = [
            ["library-available", s.jlinkAvailable()],
            ["library-path", s.jlinkLibraryPath() || "(none)"],
            ["library-version", s.jlinkVersion() || "(none)"]
        ];
        rows.push(["transport", c.cfg.transport]);
        rows.push(["connected", s.connected]);
        rows.push(["description", s.description || "(closed)"]);
        rows.push(["error", res.ok ? (s.errorString || "(none)") : res.msg]);
        host.out(keyValueTable(rows));
        if (!s.connected)
            return { ok: false, errors: [{ msg: res.ok ? "not connected" : res.msg }] };
        return { ok: true, text: "" };
    }

    // --- tap ----------------------------------------------------------------
    function tapVerb(node, opts) {
        var c = configWith(opts, ["channel", "file", "seconds", "text"]);
        if (c.error) return { ok: false, errors: [{ msg: c.error }] };
        var p = c.params;
        var chNum = p.channel !== undefined ? parseInt(p.channel, 10) : c.cfg["log-channel"];
        if (isNaN(chNum)) return { ok: false, errors: [{ msg: "channel= must be an int" }] };
        var asText = p.text === "true" || p.text === "yes";
        var seconds = p.seconds !== undefined ? parseFloat(p.seconds) : 0;

        var res = r.ensureOpen(c.cfg);
        if (!res.ok) return { ok: false, errors: [{ msg: res.msg }] };

        // As it comes: no terminal, no UTF-8, no lines.
        var sink = null;
        if (p.file) {
            sink = new QFile(p.file);
            if (!sink.open(QIODevice.WriteOnly))
                return { ok: false, errors: [{ msg: "cannot write '" + p.file + "'" }] };
        } else if (!host.modal) {
            sink = new QFile("/dev/stdout");
            sink.open(QIODevice.WriteOnly);
        }

        var ch = r.session.channel(chNum);
        var bytes = 0;
        var stopped = false;

        function emit(chunk, len) {
            bytes += len;
            if (sink) sink.write(chunk);
            else host.out(String(chunk));
        }
        var onData = function (d) { emit(d, d.byteLength); };
        var onText = function (t) { emit(t, t.length); };
        if (asText) ch.textReceived.connect(onText);
        else ch.dataReceived.connect(onData);

        function stop() {
            if (stopped) return;
            stopped = true;
            if (asText) ch.textReceived.disconnect(onText);
            else ch.dataReceived.disconnect(onData);
            if (sink) { sink.flush(); sink.close(); }
            // To stderr, since stdout is the capture.
            host.err("tap: " + bytes + " bytes from channel " + chNum);
            host.finish(0);
        }

        host.hold();
        if (seconds > 0) setTimeout(stop, Math.round(seconds * 1000));
        if (typeof onSignal === "function") onSignal("SIGINT", stop);
        r.session.closed.connect(stop);

        return { ok: true, text: "capturing channel " + chNum +
                 (p.file ? " to " + p.file : "") +
                 (seconds > 0 ? " for " + seconds + "s" : " — Ctrl-C to stop") };
    }

    // --- exec ---------------------------------------------------------------
    function execVerb(node, opts) {
        var c = configWith(opts,
            ["cmd", "channel", "timeout", "gap", "echo", "raw"]);
        if (c.error) return { ok: false, errors: [{ msg: c.error }] };
        var p = c.params;
        // `exec kernel version`, `exec cmd="kernel version"` and `exec kernel version timeout=500`
        // are the same. Words go as they were typed: quotes in them are for the device.
        var words = p.cmd !== undefined ? [p.cmd] : [];
        var args = (opts && opts.args) || [];
        for (var i = 0; i < args.length; i++)
            if (args[i].indexOf("=") === -1) words.push(opts.rawArgs ? opts.rawArgs[i] : args[i]);
        var cmd = words.join(" ");
        if (!cmd) return { ok: false, errors: [{ msg: "exec needs cmd=<text>" }] };

        var timeout = p.timeout !== undefined ? parseInt(p.timeout, 10) : 2000;
        var gap = p.gap !== undefined ? parseInt(p.gap, 10) : 300;
        var keepEcho = p.echo === "true";
        var keepAnsi = p.raw === "true";

        var res = r.ensureOpen(c.cfg);
        if (!res.ok) return { ok: false, errors: [{ msg: res.msg }] };

        var ch = r.shellChannel(c.cfg);
        var buf = "";
        var gapTimer = null;
        var hardTimer = null;
        var finished = false;

        function onText(t) {
            buf += t;
            if (gapTimer !== null) clearTimeout(gapTimer);
            gapTimer = setTimeout(function () { finish(true); }, gap);
        }
        ch.textReceived.connect(onText);

        function finish(sawData) {
            if (finished) return;
            finished = true;
            ch.textReceived.disconnect(onText);
            if (gapTimer !== null) clearTimeout(gapTimer);
            if (hardTimer !== null) clearTimeout(hardTimer);
            var text = keepAnsi ? buf : ansiStrip(buf);
            // The first line back is the echo of the command.
            if (!keepEcho) {
                var nl = text.indexOf("\n");
                var firstLine = (nl >= 0 ? text.slice(0, nl) : text).replace(/[\r\s]+$/, "");
                if (firstLine.indexOf(cmd) >= 0)
                    text = nl >= 0 ? text.slice(nl + 1) : "";
            }
            host.out(text.replace(/\n$/, ""));
            if (!sawData) host.err("exec: no reply within " + timeout + " ms");
            host.finish(sawData ? 0 : 1);
        }

        host.hold();
        hardTimer = setTimeout(function () { finish(buf.length > 0); }, timeout);
        if (ch.writeLine(cmd) < 0) {
            finished = true;
            ch.textReceived.disconnect(onText);
            clearTimeout(hardTimer);
            return { ok: false, errors: [{ msg: "could not write to channel " +
                                               c.cfg["shell-channel"] }] };
        }
        return { ok: true, text: "" };
    }

    // --- tui ----------------------------------------------------------------

    // The default if it is not there, null if it is no number: that would be 0 in QML.
    function verbInt(p, name, def) {
        var v = p[name];
        if (v === undefined || v === "")
            return def;
        var n = parseInt(v, 10);
        return isNaN(n) ? null : n;
    }

    // The region of the CLI has the terminal, so RttShell.qml is a modal over it, not a region of its
    // own. It opens after this verb has returned. With the full screen there is nothing to scroll above
    // it, and log() keeps only so much until it closes: "split" and "both" put the log in the pane.
    function modalTui(mode, shell, log, sb) {
        var note = "";
        if (mode === "split" || mode === "both") {
            note = "mode " + mode + " is unavailable inside the shell (no scrollback " +
                   "while fullscreen) — using mix";
            mode = "mix";
        }
        core.openModal("file://" + __dirname + "/RttShell.qml", {
            session: r.session,
            logChannel: log,
            shellChannel: shell,
            mode: mode,
            scrollbackRows: sb,
            quitHint: "[Ctrl-D back]"
        }).then(function () {
            host.out("tui: closed");
        }).catch(function (e) {
            host.err("tui: " + (e && e.message ? e.message : e));
        });
        return { ok: true, text: note };
    }

    function tuiVerb(node, opts) {
        var c = configWith(opts, ["mode", "shell-rows", "scrollback"]);
        if (c.error) return { ok: false, errors: [{ msg: c.error }] };
        var p = c.params;
        var mode = p.mode || "split";
        if (mode !== "split" && mode !== "mix" && mode !== "both")
            return { ok: false, errors: [{ msg: "mode must be split, mix or both" }] };
        var rows = verbInt(p, "shell-rows", 0);
        var sb = verbInt(p, "scrollback", 1000);
        if (rows === null)
            return { ok: false, errors: [{ msg: "shell-rows must be a number" }] };
        if (sb === null)
            return { ok: false, errors: [{ msg: "scrollback must be a number" }] };

        // The TUI starts without a connection as well, and shows why in its status bar.
        var shell = r.shellChannel(c.cfg);
        var log = r.logChannel(c.cfg);
        r.ensureOpen(c.cfg);

        // Whoever registered a handler for it can show a modal, whatever the host is.
        if (core.modalSupported())
            return modalTui(mode, shell, log, sb);

        var comp = Qt.createComponent("file://" + __dirname + "/rtt-tui.qml");
        if (comp.status !== 1)
            return { ok: false, errors: [{ msg: comp.errorString() }] };
        var ui = comp.createObject(null, {
            session: r.session,
            logChannel: log,
            shellChannel: shell,
            mode: mode,
            shellRowsHint: rows,
            scrollbackRows: sb
        });
        if (ui === null)
            return { ok: false, errors: [{ msg: "failed to instantiate rtt-tui.qml" }] };
        // An open session keeps the process, a failed one does not. Qt.exit() ends it anyway.
        host.hold();
        r.ui = ui;
        return { ok: true, text: "" };
    }

    // --- open / close -------------------------------------------------------
    function openVerb(node, opts) {
        var c = configWith(opts, []);
        if (c.error) return { ok: false, errors: [{ msg: c.error }] };
        var res = r.ensureOpen(c.cfg);
        if (!res.ok) return { ok: false, errors: [{ msg: res.msg }] };
        return { ok: true, text: r.session.description || "connected" };
    }

    function closeVerb() {
        r.session.close();
        return { ok: true, text: "closed" };
    }

    core = cli.tree(cli.container({
        children: {
            // What the user sets.
            session: cli.singleton({
                backend: cli.array([defaultConfig()]),
                schema: SESSION_SCHEMA
            }),
            // What the device says. Not in /session: `set connected=true` would mean nothing.
            status: cli.singleton({ backend: cli.qobject(r.session) })
        },
        verbs: [
            cli.verb("probe", probeVerb, [],
                "probe — report the J-Link library, then open and report the link\n" +
                "  probe [<field>=<value> ...]   exits 0 only when connected"),
            cli.verb("tap", tapVerb, [],
                "tap — RAW capture off one channel (no emulator, no stripping)\n" +
                "  tap [channel=N] [file=<path>] [seconds=N] [text=true]"),
            cli.verb("exec", execVerb, [],
                "exec — send one shell command, print the reply, exit\n" +
                "  exec <words...>   (bare words join; cmd=<word> is equivalent)\n" +
                "  [channel=N] [timeout=2000] [gap=300] [echo=true] [raw=true]"),
            cli.verb("tui", tuiVerb, [],
                "tui — the interactive two-pane RTT terminal\n" +
                "  tui [mode=split|mix|both] [shell-rows=N] [scrollback=N]\n" +
                "  from this shell it opens fullscreen over the prompt (Ctrl-D\n" +
                "  returns); split/both degrade to mix — no scrollback while fullscreen"),
            cli.verb("open", openVerb, [],
                "open — establish the link and keep it (for several execs)\n  open [<field>=<value> ...]"),
            cli.verb("close", closeVerb, [], "close — drop the link\n  close")
        ]
    }));

    return { core: core, rtt: r, config: config };
}

// --- Entry point ------------------------------------------------------------

// `--help` and `-h` become `?`; any other `--flag` fails with a message about field=value.
function argvLine(args) {
    if (args.length && (args[0] === "--help" || args[0] === "-h")) return { line: "?" };
    for (var i = 0; i < args.length; i++) {
        if (args[i].indexOf("--") === 0)
            return { error: "rtt-cli: '" + args[i] + "' — options are field=value, " +
                            "not --flag (try: rtt-cli.js --help)" };
    }
    // The shell took the quotes of cmd="kernel version" away; a bare word goes as it is.
    return { line: args.map(function (a) { return a.indexOf("=") > 0 ? cli.quote(a) : a; }).join(" ") };
}

function main() {
    var parsed = argvLine(argv.slice(1));
    if (parsed.error) {
        console.error(parsed.error);
        exit(2);
        return;
    }

    if (!parsed.line) {
        // The shell. cli.runTui keeps the process by itself.
        var ref = {};
        var built = build(modalHost(ref));
        ref.region = cli.runTui(built.core);
        return;
    }

    var host = oneShotHost();
    // For the exit code: whether it worked, not what the text looks like.
    var res = build(host).core.dispatchOk(parsed.line);
    if (res.text) console.log(res.text);
    // A verb that goes on has called host.hold(), and ends the process itself.
    if (!host.holding()) exit(res.ok ? 0 : 1);
}

if (typeof module !== "undefined") {
    module.exports = { build: build, argvLine: argvLine,
                       oneShotHost: oneShotHost, modalHost: modalHost,
                       SESSION_SCHEMA: SESSION_SCHEMA, ansiStrip: ansiStrip };
} else {
    main();
}
