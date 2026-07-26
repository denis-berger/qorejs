// Dashboard for proc-device.qml — real host vitals, rendered on YOUR terminal
// while the numbers come from somewhere else.
//
//   qorejs --serve-state examples/device/proc-device.qml 0.0.0.0:4242   # on the box
//   qorejs --remote-state <box>:4242 examples/device/proc-app.qml       # here
//
// Nothing below mentions a socket: `ProcHost` is a generated proxy type and the
// bindings are ordinary QML bindings. Note the two client-side behaviors worth
// seeing on a real link:
//   * `Remote.connected` goes false when the box goes away, and every value
//     FREEZES at its last reading (§10.8) — a dashboard must say so, or it
//     shows stale numbers as if they were live.
//   * the connect-time dump lands a beat AFTER this document loads, so the
//     first frame renders zeros. Bindings fix themselves; imperative reads in
//     Component.onCompleted would not.
import QtQml
import Tui
import Device

Screen {
    id: root

    property string lastAlarm: ""
    property string callResult: ""

    ProcHost {
        id: host
        onMemoryLow: function (availableKb, totalKb) {
            root.lastAlarm = "LOW MEMORY: " + (availableKb / 1024).toFixed(0) + " MiB of " +
                             (totalKb / 1024).toFixed(0) + " MiB free"
        }
    }

    function hms(s) {
        var d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60);
        return (d ? d + "d " : "") + h + "h " + m + "m"
    }

    Vbox {
        padding: 1

        Label { markup: "[b][fg=#5fd7ff]" + host.hostname + "[/] — remote vitals[/]" }
        Label {
            text: Remote.connected ? "link: connected" : "link: LOST — values frozen"
            fg: Remote.connected ? 0x888888 : 0xff5f5f
        }
        Label { text: "" }

        Label { text: host.kernel + "  (" + host.arch + ")" }
        Label { text: "uptime:  " + root.hms(host.uptimeSeconds) }
        Label { text: "load:    " + host.load1.toFixed(2) + "  " + host.load5.toFixed(2) +
                      "   procs: " + host.processCount }
        Label { text: "" }

        Label { text: "memory  " + ((host.memTotalKb - host.memAvailableKb) / 1024).toFixed(0) +
                      " / " + (host.memTotalKb / 1024).toFixed(0) + " MiB" }
        Progress {
            Tui.fillWidth: true
            showPercent: true
            value: host.memUsedPercent / 100
            fg: host.memUsedPercent > 90 ? 0xff5f5f : 0x5fd75f
        }
        Label { text: "" }

        Label {
            text: host.cpuTempC >= 0 ? "cpu temp: " + host.cpuTempC.toFixed(1) + " °C"
                                     : "cpu temp: (no thermal zone on that host)"
        }
        Label { text: root.lastAlarm; fg: 0xff5f5f }
        Label { text: root.callResult; fg: 0x888888 }
        Label { text: "" }

        Button {
            text: "Refresh now"
            focus: true
            // A remote method call: the device re-polls /proc immediately
            // instead of waiting for its next tick.
            onClicked: {
                host.refresh().then(function (up) {
                    root.callResult = "refresh() -> uptime " + root.hms(up)
                }).catch(function (e) {
                    root.callResult = "refresh() failed: " + e.message
                })
            }
        }
        Label { text: "" }
        Label { text: "Tab/Enter refreshes · 'q' or Ctrl-C quits"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    onKeyPressed: function (key, text) { if (text === "q") Qt.quit() }
}
