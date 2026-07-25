// Headless (buffer-TTY) proof that a Tui Screen renders REMOTE device state.
// Imports the Device proxy module (fed over a WebSocket by serve-state.js) and
// binds Labels to the streamed properties, exactly like examples/device/app.qml.
// A Timer waits for the first streamed values, reads the captured frame, and
// asserts the remote systemDescription + a live cpuTemperature appear in it.
//
//   QML_IMPORT_PATH=examples/device/proxy QOREJS_TTY=buffer \
//     qorejs tests/tui/fixtures/rung5-tui.qml host:port
import QtQml
import Tui
import Device

Screen {
    id: root

    SystemInfo { id: sys }

    Vbox {
        padding: 1
        Label { text: "link: " + (Remote.connected ? "connected" : "…") }
        Label { text: "desc: " + sys.systemDescription }
        Label { text: "cpu:  " + sys.cpuTemperature.toFixed(1) }
    }

    // Poll the CAPTURED frame (not the live properties) — rendering is scheduled
    // async, so the frame lags a streamed property change by a tick. Succeed only
    // once the remote data is actually on screen; the guard below catches failure.
    property var _poll: Timer {
        interval: 100; running: true; repeat: true
        onTriggered: {
            // The capture is a concatenation of diff frames: cursor moves land
            // between cells, so inter-word spaces vanish. Match diff-safe tokens:
            // "synthetic" only comes from the remote dump, and a >=40.0 temp only
            // from a streamed update (the initial local value is 0.0).
            var frame = root.ttyCapturedOutput();
            if (frame.indexOf("synthetic") >= 0 && /[4-8][0-9]\.0/.test(frame)) {
                console.error("RUNG5_TUI_OK");
                Qt.quit();
            }
        }
    }

    property var _guard: Timer {
        interval: 6000; running: true
        onTriggered: { console.error("RUNG5_TUI_FAIL timeout connected=" + Remote.connected + " desc=" + JSON.stringify(sys.systemDescription) + " cpu=" + sys.cpuTemperature + " frame=" + JSON.stringify(root.ttyCapturedOutput().replace(/\[[0-9;]*[A-Za-z]/g, ""))); Qt.quit(); }
    }
}
