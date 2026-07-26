// Renders examples/device/proc-app.qml's data source headless: proof that the
// NON-synthetic device (examples/device/proc-device.qml — real /proc and /sys
// readings) survives the same round trip as the toy one. The synthetic device
// publishes values it made up; this one publishes what the kernel says, which
// is the case that exercises the server's type filter against real strings,
// ints and doubles at once.
//
//   QOREJS_TTY=buffer qorejs --remote-state host:port fixtures/rung5-proc.qml
import QtQml
import Tui
import Device

Screen {
    id: root

    ProcHost { id: host }

    Vbox {
        padding: 1
        Label { text: "host: " + host.hostname }
        Label { text: "kern: " + host.kernel }
        Label { text: "up:   " + host.uptimeSeconds.toFixed(0) }
        Label { text: "mem%: " + host.memUsedPercent.toFixed(1) }
    }

    // Poll the CAPTURED frame: rendering is scheduled async, so it lags a
    // streamed property change by a tick (see fixtures/rung5-tui.qml).
    property var _poll: Timer {
        interval: 100; running: true; repeat: true
        onTriggered: {
            var frame = root.ttyCapturedOutput();
            // Diff frames drop inter-word spaces (cursor moves land between
            // cells), so match single tokens. A non-empty hostname and a
            // non-zero uptime can only have come off the wire.
            if (host.hostname.length > 0 && frame.indexOf(host.hostname) >= 0 &&
                host.uptimeSeconds > 0 && host.memUsedPercent > 0) {
                console.error("RUNG5_PROC_OK host=" + host.hostname +
                              " up=" + host.uptimeSeconds.toFixed(0) +
                              " mem=" + host.memUsedPercent.toFixed(1));
                Qt.quit();
            }
        }
    }

    property var _guard: Timer {
        interval: 8000; running: true
        onTriggered: {
            console.error("RUNG5_PROC_FAIL connected=" + Remote.connected +
                          " host=" + JSON.stringify(host.hostname) +
                          " up=" + host.uptimeSeconds + " mem=" + host.memUsedPercent);
            Qt.quit();
        }
    }
}
