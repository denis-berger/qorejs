// Regression: a call() in flight when the link drops MUST reject (Remote.
// _failPending). The hang-server accepts, reads our call frame, then closes
// without replying — so the promise is pending until onClosed fires _failPending.
// Pass = .catch fires (reject reached); fail = .then fires (a `ret` leaked) or
// timeout.
//
//   QML_IMPORT_PATH=examples/device/proxy qorejs rung5-pending.qml host:port
import QtQml
import Device

QtObject {
    id: t

    property SystemInfo sys: SystemInfo {}

    property var _c: Connections {
        target: Remote
        function onConnectedChanged() {
            if (!Remote.connected) return;
            // toggleLed -> Remote.call -> sends {t:"call"}. The hang-server
            // never answers; when it closes the link the promise must reject.
            t.sys.toggleLed().then(function (v) {
                console.error("RUNG5_PENDING_FAIL resolved=" + v);
                Qt.exit(1);
            }).catch(function (e) {
                console.error("RUNG5_PENDING_OK " + e.message);
                Qt.exit(0);
            });
        }
    }

    property var _guard: Timer {
        interval: 6000; running: true
        onTriggered: {
            console.error("RUNG5_PENDING_FAIL timeout connected=" + Remote.connected);
            Qt.exit(1);
        }
    }
}
