#!/usr/bin/env bash
# requires: httpserver network
# A server belongs to the engine it was made in. It used one pointer per thread,
# which the last require() of the plugin had set: a served document that required
# it silenced the host for every other visitor, and a document that only imported
# the QML module never had an engine (plans/030-global-review.md, R3-2, R3-3).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"; ML="$(dirname "$BIN")/qoreml"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0

cat >"$tmp/host.js" <<'JS'
var N = require("qore:network"), H = require("qore:httpserver");
var web = new H.HttpServer(), seen = [];
web.get("/", function (r) { return "you asked for " + r.path });
var port = web.listen("127.0.0.1", 0), nam = new N.QNetworkAccessManager();
function ask(then) {
    var r = nam.get(new N.QNetworkRequest("http://127.0.0.1:" + port + "/"));
    r.finished.connect(function () { seen.push(r.statusCode() + " " + r.readAll().toString()); then() });
}
var s = new Session();
ask(function () {
    s.evaluate("require('qore:httpserver'); require('qore:network'); 1");
    ask(function () {
        N.QHostInfo.lookup("127.0.0.1").then(function (list) {
            seen.push("lookup " + list.length);
            s.destroy(); gc();
            ask(function () { print(seen.join("|")); exit(0) });
        });
    });
});
setTimeout(function () { print("timeout after " + seen.join("|")); exit(1) }, 5000);
JS
out=$(timeout 15 "$BIN" "$tmp/host.js" 2>&1); rc=$?
a="200 you asked for /"
if [ $rc = 0 ] && [ "$out" = "$a|$a|lookup 1|$a" ]; then echo "  ok: a session that requires the module leaves the host's server alone"
else echo "FAIL: host and session: exit $rc: $out"; fail=1; fi

cat >"$tmp/server.qml" <<'QML'
import QtQml
import Qore.HttpServer
import Qore.Network
QtObject {
    id: root
    property var seen: []
    property HttpServer web: HttpServer {}
    property NetworkAccessManager nam: NetworkAccessManager {}
    property NetworkRequest req: NetworkRequest {}
    property Timer done: Timer { interval: 0; onTriggered: { console.log(root.seen.join("|")); Qt.exit(0) } }
    property Timer late: Timer { interval: 5000; running: true; onTriggered: { console.log("timeout " + root.seen); Qt.exit(1) } }
    function ask(path, then) {
        req.setUrl("http://127.0.0.1:" + web.serverPort() + path)
        const r = nam.get(req)
        r.finished.connect(() => { seen.push(r.statusCode() + " " + r.readAll()); then() })
    }
    Component.onCompleted: {
        web.get("/", req => "from " + req.path)
        web.get("/later", req => new Promise(resolve => resolve([1, 2])))
        web.stream("GET", "/stream", (req, res) => { res.write("a"); res.end("b") })
        web.listen("127.0.0.1", 0)
        ask("/", () => ask("/later", () => ask("/stream", () => done.start())))
    }
}
QML
for bin in "$BIN" "$ML"; do
    out=$(QML_IMPORT_PATH="$(dirname "$BIN")/qml" timeout 15 "$bin" "$tmp/server.qml" 2>&1); rc=$?
    if [ $rc = 0 ] && [[ $out == *"200 from /|200 [1,2]|200 ab"* ]]; then echo "  ok: $(basename "$bin"): a server made in QML"
    else echo "FAIL: $(basename "$bin"): exit $rc: $out"; fail=1; fi
done
[ $fail = 0 ] && echo "OK: http engines"
exit $fail
