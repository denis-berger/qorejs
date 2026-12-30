// What proc-device.qml publishes, on another computer:
//
//   qorejs --serve-state examples/device/proc-device.qml 0.0.0.0:4242   # on the box
//   qorejs --remote-state <box>:4242 examples/device/proc-app.qml       # here
//
// `ProcHost` is generated, and used like any type. When the box is gone, `Remote.connected` is
// false and the values stay as they were: a page has to say so. The first values come a
// moment after this document: bindings follow, a read in Component.onCompleted would not.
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
            // Reads /proc on the device now, not with its next tick.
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
