#!/usr/bin/env qorejs
// rtt — SEGGER RTT tooling as a hierarchical CLI (plans/023-rtt-cli.md).
//
// Embedded targets with no spare UART talk over RTT: a ring buffer in target RAM
// that a debug probe reads without halting the CPU. Zephyr conventionally puts
// its shell on channel 0 (up+down) and its log backend on channel 1 (up only).
//
// Four recurring questions, one verb each:
//   probe   is anything attached, is the library there, is the claim free?
//   tap     what is on the wire, byte for byte? (RAW dataReceived, no emulator)
//   exec    what does the device answer to ONE command? (scriptable, greppable)
//   tui     the interactive two-pane terminal (examples/rtt-tui.qml standalone,
//           or examples/RttShell.qml fullscreen over the modal shell's prompt)
//
// Usage — argv is dispatched as ONE lib/cli.js line, so the grammar is
// character-identical in a shell script and at the modal prompt. Options are
// `field=value`, NOT `--flag`:
//
//   qorejs examples/rtt-cli.js probe
//   qorejs examples/rtt-cli.js probe device=NRF52840_XXAA
//   qorejs examples/rtt-cli.js tap channel=1 file=cap.bin seconds=5
//   qorejs examples/rtt-cli.js exec kernel version
//   qorejs examples/rtt-cli.js tui mode=split
//   qorejs examples/rtt-cli.js                 # no args -> modal shell (?/Tab)
//   qorejs examples/rtt-cli.js --help          # rewritten to '?'
//
// Connection settings live in /session (`set device=... speed=4000`), and every
// root verb takes the same field=value tokens as a one-command override. Defaults
// come from $QOREJS_RTT_* (QOREJS_RTT_DEVICE, QOREJS_RTT_SHELL_PORT, ...), so a
// bare `rtt probe` on a configured bench needs no arguments. `export` /
// `import file=<path>` is the saved connection profile — no config format to
// invent.
//
// TCP transport (no SEGGER software needed):
//   openocd -f interface/jlink.cfg -f target/nrf52.cfg
//   > rtt setup 0x20000000 0x40000 "SEGGER RTT"
//   > rtt start
//   > rtt server start 9090 0
//   > rtt server start 9091 1
//   qorejs examples/rtt-cli.js probe transport=tcp

var cli = require("../lib/cli");

// ---------------------------------------------------------------------------
// Defaults — $QOREJS_RTT_<FIELD> with '-' as '_' (shell-port -> SHELL_PORT)
// ---------------------------------------------------------------------------

function envDefault(field, fallback) {
    var key = "QOREJS_RTT_" + field.replace(/-/g, "_").toUpperCase();
    var v = (typeof Sys !== "undefined") ? Sys.getenv(key, "") : "";
    return v !== "" ? v : fallback;
}

function envInt(field, fallback) {
    var n = parseInt(envDefault(field, String(fallback)), 10);
    return isNaN(n) ? fallback : n;
}

// The /session schema. Field names are the option names every verb accepts.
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

// ---------------------------------------------------------------------------
// Hosts — the seam between a synchronous verb and asynchronous work
// ---------------------------------------------------------------------------
//
// cli.js verbs run synchronously inside dispatch, but tap/exec are not
// synchronous: they return a short status envelope at once and do the real work
// from signal handlers, writing through host.out(). Two hosts implement that
// contract; nothing in lib/cli.js knows about either.

// One-shot host: output is stdout, and the process exits when the verb says so.
// hold() pins the event loop (a never-firing repeating timer — the JS equivalent
// of tracker.disableAutoQuit(); quirk #5) so an async verb outlives the dispatch
// that started it.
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

// Modal-shell host: output is the InlineRegion transcript, so a running `tap`
// streams above a live prompt with no new machinery. Nothing exits.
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

// ---------------------------------------------------------------------------
// Session plumbing
// ---------------------------------------------------------------------------

function ansiStrip(s) {
    // CSI (incl. the SGR the Zephyr shell colours its prompt with), OSC up to
    // BEL/ST, and the two-character escapes. This is the ONE place stripping is
    // right — `tap` never strips (that is what it exists for).
    return String(s)
        .replace(/\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)/g, "")
        .replace(/\x1b\[[0-9;?]*[ -\/]*[@-~]/g, "")
        .replace(/\x1b[@-Z\\-_]/g, "");
}

function makeRtt(host) {
    var rtt = require("qore:jlink");
    var session = new rtt.RttSession();

    // Fatal errors are asynchronous and transport-agnostic; surface them wherever
    // the verb's own output goes rather than on stderr behind the UI.
    session.error.connect(function (msg) { host.err("rtt: " + msg); });

    // Build the open() option map for the configured transport. Returns
    // { opts } or { error }.
    function openOptions(cfg) {
        var common = { pollInterval: cfg["poll-interval"] };
        if (cfg.transport === "tcp") {
            var ports = {};
            ports[cfg["shell-channel"]] = cfg["shell-port"];
            // One rtt server per channel; when both channels share an index there
            // is only one port to name.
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

    // open() is SYNCHRONOUS on both transports (the TCP backend waits for the
    // connect, the native one drives the DLL inline) and never throws — it
    // returns false with an errorString. `opened` is emitted deferred, so there
    // is nothing to await here.
    function ensureOpen(cfg) {
        if (session.connected) return { ok: true };
        var built = openOptions(cfg);
        if (built.error) return { ok: false, msg: built.error };
        session.lineEnding = (cfg["line-ending"] === "crlf") ? "\r\n" : "\n";
        if (!session.open(built.opts))
            return { ok: false, msg: session.errorString || "open failed" };
        return { ok: true };
    }

    // Over TCP the down channel must equal the up channel — an openocd
    // `rtt server` writes socket input to its own index.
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

// ---------------------------------------------------------------------------
// Tree
// ---------------------------------------------------------------------------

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

// build(host) -> { core, rtt } — the whole tool. Exported so a test can drive
// the verbs in-process (see tests/test-rtt-cli.js).
function build(host) {
    var r = makeRtt(host);
    var core = null;   // set below; the verbs close over it

    // The live config row. cli.array copies its input, so the backend's row is
    // the single source of truth — read it back, never the local object.
    function config() {
        var items = core.node("/session").backend.list();
        return items.length ? items[0] : defaultConfig();
    }

    // Every root verb also accepts trailing field=value overrides, merged onto
    // /session for that one command, so a one-shot invocation never needs two
    // dispatches. Values arrive as strings; coerce against the schema.
    // `own` names the verb's OWN options (channel=, file=, mode=, ...); anything
    // in neither list is a typo and is refused — in a debug tool, silently
    // ignoring `chanel=1` is worse than failing.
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
        // The open attempt comes FIRST even though the library rows print first:
        // libjlinkarm.so is loaded once per PROCESS and the first load wins, so a
        // configured library-path is only honoured while nothing has loaded —
        // and jlinkAvailable() would load the default search hit. (Which is also
        // why a pinned path that fails still reports whatever the default search
        // then finds: the `error` row is what names the pin failure.)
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

        // Raw capture: dataReceived, verbatim, to a file or to stdout. No VT
        // parser, no UTF-8 reassembly, no ANSI stripping, no line buffering
        // anywhere in the path — that is the entire value of this verb.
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
            // The count goes to stderr so stdout stays pure capture.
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
        // The command is cmd= (if given) followed by every other BARE word, joined —
        // `exec kernel version`, `exec cmd="kernel version"` and
        // `exec kernel version timeout=500` all mean the same thing. The words go as
        // they were typed: quotes in them are for the device.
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
            // The device ECHOES what it receives, so the first line back is the
            // command itself — drop it unless echo=true asked to keep it.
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

    // Verb-own integer options (shell-rows, scrollback) sit on configWith's
    // own-list, so nothing type-checks them — parse once here. Absent -> the
    // default; non-numeric -> null, which the caller reports as an error (a
    // NaN reaches QML as a 0, silently giving the pane zero history).
    function verbInt(p, name, def) {
        var v = p[name];
        if (v === undefined || v === "")
            return def;
        var n = parseInt(v, 10);
        return isNaN(n) ? null : n;
    }

    // Inside the modal shell, cli.runTui already owns the controlling terminal —
    // so the TUI cannot be a second InlineRegion (the one-controlling-terminal
    // guard refuses that, correctly). It runs as a fullscreen MODAL over the
    // CLI's own region instead: core.openModal() hands examples/RttShell.qml to
    // the front-end, which swaps the prompt for it and settles the promise on
    // done(). The verb still returns synchronously — the modal opens once the
    // dispatch that requested it has unwound.
    //
    // "split" and "both" cannot survive the swap: while the region is fullscreen
    // there IS no scrollback above it (log() buffers to a capped ring and
    // replays on close), so log lines would vanish for the length of the
    // session. Route them into the pane instead and say so, rather than
    // dropping them quietly.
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

        // A failed open is NOT fatal here: the TUI starts anyway and shows the
        // reason in its status bar — "J-Link tools not found" belongs on screen.
        var shell = r.shellChannel(c.cfg);
        var log = r.logChannel(c.cfg);
        r.ensureOpen(c.cfg);

        // The truthful signal is the registered handler, not the host flavour:
        // any front-end that registered one (lib/cli-tui.qml does in
        // Component.onCompleted) can host a modal.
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
        // Pin the loop: an open session holds a tracker refcount, but a FAILED
        // open holds none — and that is exactly when the TUI must stay up to say
        // why. Qt.exit() force-quits regardless.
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
            // What the user typed: connection settings, replayable via
            // export/import as a saved profile.
            session: cli.singleton({
                backend: cli.array([defaultConfig()]),
                schema: SESSION_SCHEMA
            }),
            // What the device reports: the LIVE RttSession, reflected from its
            // Q_PROPERTYs. Deliberately a different node from /session — config
            // and state have different lifetimes, and merging them would make
            // `set connected=true` look meaningful.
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

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

// argv is dispatched as ONE cli.js line. `--help`/`-h` is rewritten to the CLI's
// own '?'; any other `--flag` fails with a message naming the field=value form.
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
        // No args: the modal shell. cli.runTui pins the loop itself.
        var ref = {};
        var built = build(modalHost(ref));
        ref.region = cli.runTui(built.core);
        return;
    }

    var host = oneShotHost();
    // dispatchOk, not dispatch: the exit code is the envelope's `ok` bit, never
    // a sniff of the rendered text.
    var res = build(host).core.dispatchOk(parsed.line);
    if (res.text) console.log(res.text);
    // An async verb took host.hold() and owns the exit; everything else is done.
    if (!host.holding()) exit(res.ok ? 0 : 1);
}

if (typeof module !== "undefined") {
    module.exports = { build: build, argvLine: argvLine,
                       oneShotHost: oneShotHost, modalHost: modalHost,
                       SESSION_SCHEMA: SESSION_SCHEMA, ansiStrip: ansiStrip };
} else {
    main();
}
