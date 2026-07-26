// Regression for the embedded-module seam the --remote-state mode stands on
// (app/qorejs/remote-state-host.js does `require(':/qorejs/device-proxy.js')`).
// Four facts, each of which would silently break the mode:
//   1. require() resolves a ":/…" request, and "qrc:/…" hits the SAME cache
//      entry (require.cpp normalizes the scheme so a module loads once).
//   2. __dirname inside such a module is ":/qorejs" — proven transitively:
//      writeModule finds device-remote.qml only via __dirname.
//   3. QFile::copy pulls the relay OUT of the resource byte-identically.
//   4. a re-run into the same dir still works — the copy lands read-only
//      (0444, resource permissions), so writeModule's Fs.remove before it is
//      load-bearing, not cosmetic.
var t = require("../lib/test");

var proxy = require(":/qorejs/device-proxy.js");

var IFACE = {
    typeName: "Probe",
    properties: [{ name: "temp", type: "double", writable: false,
                   constant: false, notify: "tempChanged" }],
    signals: [], methods: [], enums: []
};

function readAll(path) {
    var f = new QFile(path);
    t.ok(f.open(QIODevice.ReadOnly), "open " + path);
    var b = f.readAll();
    f.close();
    return String(b);
}

t.run("require resolves a qrc module, once", function () {
    t.equal(proxy.MODULE, "Device", "the embedded generator loaded");
    t.equal(typeof proxy.generateType, "function", "exports came through");
    t.ok(require("qrc:/qorejs/device-proxy.js") === proxy,
         "qrc:/ and :/ share one cache entry");
    t.throws(function () { require(":/qorejs/no-such-module.js"); },
             "a missing resource throws");
});

t.run("a qrc module's __dirname stays in the resource tree", function () {
    // writeModule copies the relay from beside device-proxy.js — i.e. from
    // __dirname. If __dirname were not ":/qorejs" this would throw or produce
    // a file that isn't the embedded relay.
    var tmp = new QTemporaryDir();
    t.ok(tmp.isValid(), "temp dir");
    var dir = proxy.writeModule(tmp.path(),
                                [{ name: "Probe",
                                   source: proxy.generateType("Probe", IFACE, 0) }]);
    t.equal(readAll(dir + "/Remote.qml"),
            readAll(":/qorejs/device-remote.qml"),
            "the relay is the embedded one, byte for byte");

    // The copy is read-only (resource permissions). Re-running must still work.
    var again = proxy.writeModule(tmp.path(),
                                  [{ name: "Probe",
                                     source: proxy.generateType("Probe", IFACE, 0) }]);
    t.equal(again, dir, "same module dir");
    t.equal(readAll(dir + "/Remote.qml"),
            readAll(":/qorejs/device-remote.qml"),
            "relay survives a regeneration into the same dir");
});

t.summary();
