import QtQml
import Tui

// The state of a device, drawn there and shown here, without SSH:
//
//   on the device:   qorejs --serve examples/tui/remote-dashboard.qml
//   from a laptop:   qorejs --remote-ui device-host:4242
//   in a browser:    qorejs --serve-web examples/tui/remote-dashboard.qml   (on the device)
//   or here:         qorejs examples/tui/remote-dashboard.qml
//
// q ends it. Served, it has a `ttyDevice` and emits `done`, which ends only this session. Qt.quit()
// would end a host without sessions (examples/remote-screen.js).

Screen {
    id: root
    signal done()

    property bool served: ttyDevice !== null
    property string host: QSysInfo.machineHostName()
    property string kernel: QSysInfo.kernelVersion()
    property string arch: QSysInfo.currentCpuArchitecture()
    property string product: QSysInfo.prettyProductName()

    property real memUsed: 0        // 0..1
    property string memText: "—"
    property string loadText: "—"
    property string uptimeText: "—"
    property string clock: "—"

    function readProc(path) {
        var f = new QFile(path)
        if (!f.open(QIODevice.ReadOnly))
            return ""
        var s = f.readAll().toString()
        f.close()
        return s
    }

    function refresh() {
        // /proc/loadavg: "0.08 0.17 0.24 2/1308 71848"
        var la = readProc("/proc/loadavg").trim().split(/\s+/)
        if (la.length >= 3)
            root.loadText = la[0] + "  " + la[1] + "  " + la[2] + "   (1 / 5 / 15 min)"

        // /proc/meminfo: MemTotal / MemAvailable in kB
        var total = 0, avail = 0
        var lines = readProc("/proc/meminfo").split("\n")
        for (var i = 0; i < lines.length; i++) {
            var m = lines[i].match(/^(MemTotal|MemAvailable):\s+(\d+)\s+kB/)
            if (m) { if (m[1] === "MemTotal") total = +m[2]; else avail = +m[2] }
        }
        if (total > 0) {
            var used = total - avail
            root.memUsed = used / total
            root.memText = (used / 1024 / 1024).toFixed(2) + " / " +
                           (total / 1024 / 1024).toFixed(2) + " GiB"
        }

        // /proc/uptime: "12345.67 ..." seconds
        var up = parseFloat(readProc("/proc/uptime").split(/\s+/)[0])
        if (up > 0) {
            var d = Math.floor(up / 86400), h = Math.floor((up % 86400) / 3600)
            var mm = Math.floor((up % 3600) / 60)
            root.uptimeText = (d ? d + "d " : "") + h + "h " + mm + "m"
        }

        root.clock = new Date().toTimeString().split(" ")[0]
    }

    function quit() {
        if (root.served) root.done()      // let the --serve host tear us down
        else Qt.exit(0)                   // standalone: end the single process
    }

    onKeyPressed: (key, text) => { if (text === "q") root.quit() }
    onInterrupted: root.quit()

    Component.onCompleted: root.refresh()
    Timer { interval: 1000; repeat: true; running: true; onTriggered: root.refresh() }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label {
            Tui.fillWidth: true
            fg: 0x000000; bg: 0x00CCCC
            text: "  " + root.host + "  —  device dashboard" +
                  (root.served ? "  [remote]" : "  [local]") + "        " + root.clock
        }

        Vbox {
            spacing: 0
            Label { text: "System"; fg: 0x00CC00 }
            Label { fg: 0xAAAAAA; text: "  " + root.product }
            Label { fg: 0xAAAAAA; text: "  kernel " + root.kernel + "   " + root.arch }
            Label { fg: 0xAAAAAA; text: "  uptime " + root.uptimeText }
        }

        Vbox {
            spacing: 0
            Tui.fillWidth: true
            Label { text: "Memory"; fg: 0x00CC00 }
            Progress {
                Tui.fillWidth: true
                value: root.memUsed
                showPercent: true
                fg: root.memUsed > 0.85 ? 0xFF4444
                    : root.memUsed > 0.6 ? 0xFF8800 : 0x00CC66
            }
            Label { fg: 0xAAAAAA; text: "  " + root.memText }
        }

        Vbox {
            spacing: 0
            Label { text: "Load average"; fg: 0x00CC00 }
            Label { fg: 0xAAAAAA; text: "  " + root.loadText }
        }

        Label {
            Tui.flexGrow: 1
            Tui.fillWidth: true
            fg: 0x666666
            text: ""    // spacer
        }

        Label { fg: 0x888888; text: "  press q to quit" }
    }
}
