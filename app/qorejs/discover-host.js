// `qorejs --discover [seconds]`: lists the hosts announced on the LAN, and how to reach one.
//
//   NAME            MODE    ADDRESS                   HOST
//   cm4 (state)     state   wss://192.168.0.5:4242    cm4.local
//
// Exits with 0, also when there is none, or with 1 without mDNS.
var shared = require(':/qorejs/remote-shared.js');

var secs = argv.length > 1 ? parseFloat(argv[1]) : 2;
if (!(secs > 0)) {
    print("usage: qorejs --discover [seconds]");
    exit(1);
} else {
    shared.browseMdns(secs * 1000, function (err, list) {
        if (err) { console.error("qorejs: " + err); exit(1); return; }
        if (!list.length) {
            print("no qorejs hosts announced on the LAN (_qorejs._tcp)");
            exit(0);
            return;
        }
        var rows = [["NAME", "MODE", "ADDRESS", "HOST"]].concat(list.map(function (h) {
            return [h.name, h.mode || "?", h.url, h.host];
        }));
        var widths = [0, 1, 2].map(function (c) {
            return Math.max.apply(null, rows.map(function (r) { return r[c].length; }));
        });
        rows.forEach(function (r) {
            print(r.map(function (cell, c) {
                return c < 3 ? cell + " ".repeat(widths[c] - cell.length + 2) : cell;
            }).join(""));
        });
        print("");
        print("connect: qorejs --remote-state mdns:<name> <app.qml>   (mode state)");
        print("         qorejs --remote-ui mdns:<name>                (mode screen)");
        print("         http(s)://<host>:<port>/ in a browser         (mode state, web)");
        exit(0);
    });
}
