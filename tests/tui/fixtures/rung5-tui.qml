// A Screen shows what a device sends, as in examples/device/app.qml.
//
//   QOREJS_TTY=buffer qorejs --remote-state host:port tests/tui/fixtures/rung5-tui.qml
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
            // Only what changes is drawn, so words are not next to each other. "synthetic" comes from
            // the device alone, and so does a temperature of 40 or more: it starts with 0.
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
