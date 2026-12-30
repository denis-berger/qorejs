// Modules inside of the binary, as remote-state-host.js loads them: require() of ":/…", which is the
// same module as "qrc:/…"; __dirname is ":/qorejs" there, or writeModule() would not find
// device-remote.qml; the file comes out as it went in, also the second time.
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
    t.equal(proxy.MODULE, "State", "the embedded generator loaded");
    t.equal(typeof proxy.generateType, "function", "exports came through");
    t.ok(require("qrc:/qorejs/device-proxy.js") === proxy,
         "qrc:/ and :/ share one cache entry");
    t.throws(function () { require(":/qorejs/no-such-module.js"); },
             "a missing resource throws");
});

t.run("a qrc module's __dirname stays in the resource tree", function () {
    // writeModule reads the relay from beside device-proxy.js — i.e. from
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

    var again = proxy.writeModule(tmp.path(),
                                  [{ name: "Probe",
                                     source: proxy.generateType("Probe", IFACE, 0) }]);
    t.equal(again, dir, "same module dir");
    t.equal(readAll(dir + "/Remote.qml"),
            readAll(":/qorejs/device-remote.qml"),
            "relay survives a regeneration into the same dir");
});

t.summary();
