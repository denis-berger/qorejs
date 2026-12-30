#!/usr/bin/env bash
# requires: network dbus httpserver
# At the end the engine deletes every object, also one with a socket, a request or a registration
# that is in use, and that must not crash (plans/030-global-review.md, R3-1).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
command -v dbus-run-session >/dev/null && DBUS="dbus-run-session --" || DBUS=

cat >"$tmp/common.js" <<'JS'
var N = require("qore:network"), H = require("qore:httpserver");
var web = new H.HttpServer();
web.ws("/", function () {});
web.get("/never", function () { return new Promise(function () {}) });
web.stream("GET", "/stream", function (req, res) { res.write("x") });
web.serveStatic(argv[1], "/", function () { return new Promise(function () {}) });
var port = web.listen("127.0.0.1", 0);
function request(path) {
    var s = new N.QTcpSocket();
    s.connectToHost("127.0.0.1", port);
    s.write("GET " + path + " HTTP/1.1\r\nHost: x\r\nAccept: text/html\r\n\r\n");
    s.disconnected.connect(function () { print("the engine is gone, nobody calls this") });
    return s;
}
JS

check() {   # check <name> <code> [<prefix command>]
    { cat "$tmp/common.js"; echo "$2"; echo 'setTimeout(function () { exit(0) }, 80)'; } >"$tmp/$1.js"
    timeout 20 ${3:-} "$BIN" "$tmp/$1.js" "$tmp" >"$tmp/$1.out" 2>&1; local rc=$?
    { [ $rc = 0 ] && [ ! -s "$tmp/$1.out" ]; } \
        || echo "FAIL: $1 at exit: exit code $rc $(head -3 "$tmp/$1.out")" >"$tmp/$1.fail"
}

check request  'var o = new N.QNetworkAccessManager(); o.get(new N.QNetworkRequest("http://127.0.0.1:" + port + "/never"))' &
check answer   'request("/never")' &
check fallback 'request("/some/page")' &
check stream   'request("/stream")' &
check sockets  'var t = new N.QTcpSocket(); t.connectToHost("127.0.0.1", port); var u = new N.QUdpSocket(); u.bindAddress("127.0.0.1", 0); var l = new N.QTcpServer(); l.listen("127.0.0.1", 0); var s = new N.QSslSocket(); s.connectToHostEncrypted("127.0.0.1", port)' &
check ws       'var w = new H.WebSocket(); w.open("ws://127.0.0.1:" + port + "/"); w.closed.connect(function () { print("closed") })' &
check core     'var p = new QTimer(); p.start(1000); var f = new QFileSystemWatcher(); f.addPath(argv[1])' &
check session  'var s = new Session(); s.evaluate("var N = require(\"qore:network\"), m = new N.QNetworkAccessManager(); m.get(new N.QNetworkRequest(\"http://127.0.0.1:" + port + "/never\"))"); setTimeout(function () { s.destroy() }, 40)' &
# A binding on such an object is evaluated again when it goes.
cat >"$tmp/Bound.qml" <<'QML'
import QtQml
QtObject { property QtObject peer; property string text: peer ? "there" : "gone" }
QML
check bound    'var c = Qt.createComponent("file://" + argv[1] + "/Bound.qml"), o = c.createObject(null, { peer: request("/never") }); if (o.text !== "there") print(o.text)' &
if [ -n "$DBUS" ]; then
    check dbus 'var D = require("qore:dbus"), c = new D.DBusConnection("session"); for (var i = 0; i < 5; i++) c.exportObject("/t" + i, { interface: "io.qorejs.T", methods: { M: { call: function () {} } } })' "$DBUS" &
    cat >"$tmp/Bus.qml" <<'QML'
import QtQml
import Qore.DBus
DBusConnection {
    DBusObject { path: "/q"; interfaceName: "io.qorejs.Q"; DBusMethod { name: "M"; call: function () {} } }
}
QML
    check dbusqml 'require("qore:dbus"); var c = Qt.createComponent("file://" + argv[1] + "/Bus.qml"), o = c.createObject(null); if (!o) print(c.errorString())' "$DBUS" &
fi
wait
cat "$tmp"/*.fail 2>/dev/null && fail=1

[ $fail = 0 ] && echo "ok: exit with live objects"
exit $fail
