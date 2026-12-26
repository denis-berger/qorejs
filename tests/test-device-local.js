// The local back of the `Device` module (lib/device-local.qml + the generated
// bridge): the same proxies as over the wire, bridged to a device document in
// this engine. In a browser: tests/tui/test-wui-rung1.sh §14.
var t = require("../lib/test");
var proxy = require("../lib/device-proxy.js");

var tmp = new QTemporaryDir();
new QDir(tmp.path()).mkpath("dev");          // app.qml beside a loaded document: quirk #41
var path = tmp.path() + "/dev/dev.qml";
// `root` is the generated proxy's own id, so the proxy cannot carry a property
// of that name — nor may the bridge table, or everything after it is not bound.
proxy.writeFile(path,
    "import QtQml\nQtObject {\n    objectName: \"Local\"\n" +
    "    property int root: 1\n    property int later: 2\n" +
    "    signal fired(int n)\n" +
    "    function fire(n) { later = n; fired(n); return n }\n}\n");
var comp = Qt.createComponent("file://" + path);
var dev = comp.createObject(null);
var iface = proxy.localInterface(repl.interfaceOf(dev), dev);
dev.destroy();
proxy.writeLocalModule(tmp.path(), [{ name: "Local", source: proxy.generateType("Local", iface, 0) }],
                       path, iface);
addImportPath(tmp.path());
proxy.writeFile(tmp.path() + "/app.qml",
    "import QtQml\nimport Device\nQtObject {\n    id: t\n    property var log: []\n" +
    "    property Local a: Local { onFired: n => t.log.push(\"a\" + n) }\n" +
    "    property Local b: Local { onFired: n => t.log.push(\"b\" + n) }\n" +
    "    property Component maker: Component { Local { onFired: n => t.log.push(\"c\" + n) } }\n}\n");
var appComp = Qt.createComponent("file://" + tmp.path() + "/app.qml");
t.equal(appComp.status, 1, "app compiles: " + appComp.errorString());
var app = appComp.createObject(null);

t.run("a member the proxy cannot carry does not break the ones after it", function () {
    t.equal(app.a.later, 2, "the property declared after `root` is bound");
    t.ok(proxy.generateBridge(iface).indexOf('"root"') < 0, "the bridge table does not name it");
});

t.run("every instance of the type follows the device", function () {
    app.a.fire(5);
    t.equal(app.a.later + "," + app.b.later, "5,5", "state");
    t.equal(app.log.join(), "a5,b5", "signal");
});

var c = app.maker.createObject(app);
t.equal(c.later, 5, "one created later starts with the current state");
c.destroy();
setTimeout(function () {                    // destroy() is deferred
    t.run("a destroyed instance is let go", function () {
        var before = Log.history().length;
        app.log = [];
        app.a.fire(6);
        t.equal(app.log.join(), "a6,b6", "only the live ones hear the signal");
        var said = Log.history().slice(before).map(function (r) { return r.msg; })
                      .filter(function (m) { return /Error|null/.test(m); });
        t.equal(said.join("|"), "", "no error about the gone one");
    });
    t.summary();
}, 50);
