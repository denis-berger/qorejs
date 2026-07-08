#!/usr/bin/env qorejs
// Sequential TCP port scanner. Showcases Qore.Network QTcpSocket + the
// QCommandLineParser CLI surface. Blocking per-port waitForConnected — fine
// for a small range; a high-throughput scanner would fan out concurrently.
// Closed ports on localhost refuse instantly; a remote host that FILTERS
// (drops) closed ports will hit the full per-port timeout each, so keep the
// range small or the timeout low for remote scans.
//
//   qorejs examples/port-scan.js HOST [--start N] [--end N] [--timeout MS]
//   qorejs examples/port-scan.js 127.0.0.1
//   qorejs examples/port-scan.js 127.0.0.1 --start 1 --end 1024 --timeout 150
//   qorejs examples/port-scan.js --help

var { QTcpSocket } = require('qore:network');

function main() {
    var p = new QCommandLineParser();
    p.setApplicationDescription("Sequential TCP port scanner.");
    p.addHelpOption();
    p.addOption(new QCommandLineOption(["s", "start"], "first port", "port", "1"));
    p.addOption(new QCommandLineOption(["e", "end"], "last port", "port", "1024"));
    p.addOption(new QCommandLineOption(["t", "timeout"], "per-port timeout (ms)", "ms", "200"));
    p.addPositionalArgument("host", "host to scan");
    // --help / parse error hard-exits (throws the sentinel, unwinds evaluate);
    // the return is a host fallback if hardExit can't unwind.
    if (p.process(argv)) return;

    var pos = p.positionalArguments();
    if (pos.length < 1) {
        console.error("port-scan: HOST is required (see --help)");
        exit(1);
        return;
    }
    var host = pos[0];
    var start = parseInt(p.value("start"));
    var end = parseInt(p.value("end"));
    var timeout = parseInt(p.value("timeout"));

    console.log("scanning " + host + " ports " + start + "-" + end +
                " (timeout " + timeout + "ms)");
    var open = [];
    for (var port = start; port <= end; ++port) {
        var s = new QTcpSocket();
        s.connectToHost(host, port);
        if (s.waitForConnected(timeout)) {
            console.log("  " + port + " open");
            open.push(port);
        }
        s.abort();   // release the tracker on both the connected + filtered paths
    }
    console.log(open.length + " open port(s): " +
                (open.length ? open.join(", ") : "(none)"));
    exit(0);
}

main();
