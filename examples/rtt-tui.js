#!/usr/bin/env qorejs
// SEGGER RTT terminal — a device's log stream and its interactive shell in one
// window (plans/done/rtt-terminal.md). A real terminal-emulator shell region
// (raw keystroke passthrough) over an InlineRegion; the log stream scrolls into
// the real terminal above it, or merges in with --mode mix.
//
// Embedded targets with no spare UART talk over RTT: a ring buffer in target RAM
// that a debug probe reads without halting the CPU. Zephyr can put its shell on
// channel 0 and its log backend on channel 1, which is exactly two panes — and
// the usual host-side answer is `openocd rtt server` twice plus tmux plus two
// `nc`. This replaces that.
//
// TCP transport (works today, needs openocd):
//
//   openocd -f interface/jlink.cfg -f target/nrf52.cfg
//   > rtt setup 0x20000000 0x40000 "SEGGER RTT"
//   > rtt start
//   > rtt server start 9090 0
//   > rtt server start 9091 1
//   qorejs examples/rtt-tui.js --tcp
//
// Native transport (no openocd; needs SEGGER's libjlinkarm.so, and the probe
// must not be claimed by anything else):
//
//   qorejs examples/rtt-tui.js --device NRF52840_XXAA --speed 4000
//
// Keys: every keystroke is forwarded raw to the device's shell (it does the
//       editing and the echo). Ctrl-D quits. In split mode (default) the log
//       stream scrolls into the real terminal above the shell region; --mode
//       mix merges both channels into one terminal (Zephyr console style).

function main() {
    var p = new QCommandLineParser();
    p.setApplicationDescription(
        "Two-pane SEGGER RTT terminal: device log + interactive shell.");
    p.addHelpOption();
    p.addOption(new QCommandLineOption(["t", "tcp"],
        "use the TCP transport (openocd rtt server) instead of a J-Link probe"));
    p.addOption(new QCommandLineOption("mode",
        "where the log goes: 'split' (real terminal scrollback above the shell "
        + "pane, default), 'mix' (interleaved into the shell pane, capped at "
        + "--scrollback rows) or 'both'", "mode", "split"));
    p.addOption(new QCommandLineOption("scrollback",
        "rows of history the shell pane keeps (mix/both)", "rows", "1000"));
    p.addOption(new QCommandLineOption("shell-rows",
        "height of the shell region in rows (0 = auto, ~1/3 of the terminal)",
        "rows", "0"));
    p.addOption(new QCommandLineOption("host",
        "openocd host for --tcp", "host", "127.0.0.1"));
    p.addOption(new QCommandLineOption("shell-port",
        "TCP port of the shell channel's rtt server", "port", "9090"));
    p.addOption(new QCommandLineOption("log-port",
        "TCP port of the log channel's rtt server", "port", "9091"));
    p.addOption(new QCommandLineOption("device",
        "J-Link target device name, e.g. NRF52840_XXAA", "name"));
    p.addOption(new QCommandLineOption("speed",
        "J-Link interface speed in kHz", "khz", "4000"));
    p.addOption(new QCommandLineOption("interface",
        "J-Link target interface: swd or jtag", "iface", "swd"));
    p.addOption(new QCommandLineOption("shell-channel",
        "RTT up/down channel carrying the shell", "n", "0"));
    p.addOption(new QCommandLineOption("log-channel",
        "RTT up channel carrying the log backend", "n", "1"));
    // process() prints --help/errors and defers the exit; bail when it handled
    // one, or the body below would run after the help text.
    if (p.process(argv)) return;

    var shellCh = parseInt(p.value("shell-channel"), 10);
    var logCh = parseInt(p.value("log-channel"), 10);

    var mode = p.value("mode");
    if (mode !== "split" && mode !== "mix" && mode !== "both") {
        console.error("rtt-tui: --mode must be split, mix or both (got '" + mode + "')");
        exit(1);
        return;
    }

    var rtt = require("qore:jlink");
    var session = new rtt.RttSession();

    // The shell channel is duplex (writes go to the down channel of the same
    // index); the log channel is up-only.
    var shellChannel = session.channel(shellCh, shellCh);
    var logChannel = session.channel(logCh);
    shellChannel.name = "shell";
    logChannel.name = "log";

    var opts;
    if (p.isSet("tcp")) {
        var ports = {};
        ports[shellCh] = parseInt(p.value("shell-port"), 10);
        ports[logCh] = parseInt(p.value("log-port"), 10);
        opts = { transport: "tcp", host: p.value("host"), ports: ports };
    } else {
        opts = {
            transport: "jlink",
            device: p.value("device"),
            interface: p.value("interface"),
            speed: parseInt(p.value("speed"), 10)
        };
        if (!p.isSet("device")) {
            console.error("rtt-tui: --device is required for the J-Link transport "
                          + "(or use --tcp with openocd)");
            exit(1);
            return;
        }
    }

    // A failed open is NOT fatal: the TUI starts anyway and shows the reason in
    // its status bar, which is the whole point of the never-throw contract —
    // "J-Link tools not found, use --tcp" belongs on screen, not on stderr.
    session.open(opts);

    var comp = Qt.createComponent("file://" + __dirname + "/rtt-tui.qml");
    if (comp.status !== 1) {
        console.error("rtt-tui: " + comp.errorString());
        exit(1);
        return;
    }
    var ui = comp.createObject(null, {
        session: session,
        logChannel: logChannel,
        shellChannel: shellChannel,
        mode: mode,
        shellRowsHint: parseInt(p.value("shell-rows"), 10) || 0,
        scrollbackRows: parseInt(p.value("scrollback"), 10) || 1000
    });
    if (ui === null) {
        console.error("rtt-tui: failed to instantiate rtt-tui.qml");
        exit(1);
        return;
    }

    // Pin the event loop. An open session holds a tracker refcount, but a failed
    // open holds none — and that is exactly the case where the TUI must stay up
    // to show why. Qt.exit() force-quits regardless (lib/cli.js does the same).
    setInterval(function () {}, 0x7fffffff);
}

main();
