// requires: network lognet
// Qore.LogNet QML door (plan §7, step 2): the declarative NetworkBackend element
// reached via `import Qore.LogNet`, proving the QML-side registration AND the
// cross-.so link to the Log plugin (LogBackend base) resolve at load. A full
// round-trip: a TcpServer (import Qore.Network) receives what a connect-mode
// NetworkBackend sends when Log.get(...).inf(...) fires. Host-portable — the same
// plugins load under bare qoreml.
import QtQml
import Log
import Qore.Network
import Qore.LogNet

QtObject {
    id: root
    property string received: ""

    property var server: TcpServer {}
    property var nb: NetworkBackend { host: "127.0.0.1"; format: "json" }

    Component.onCompleted: {
        if (!server.listen("127.0.0.1", 0)) {
            console.error("FAIL: server listen");
            Qt.exit(1);
        }
        nb.port = server.serverPort();
        Log.addBackend(nb);

        server.newConnection.connect(function () {
            var c = server.nextPendingConnection();
            c.readyRead.connect(function () { root.received += String(c.readAll()); });
        });

        Log.get("qml").inf("hello-from-qml-door");
    }

    // Assert off a Timer, not onCompleted (host-portable exit timing, quirk #7).
    property var t: Timer {
        interval: 800; running: true
        onTriggered: {
            if (root.received.indexOf("hello-from-qml-door") !== -1
                && root.received.indexOf('"cat":"qml"') !== -1) {
                console.log("LOGNET_QML_OK");
                Qt.exit(0);
            } else {
                console.error("FAIL: no record over QML door: " + root.received);
                Qt.exit(1);
            }
        }
    }
}
