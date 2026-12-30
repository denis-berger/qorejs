// A device for `--serve-state`: the state of this computer, from /proc and /sys.
//
//   qorejs --serve-state examples/device/proc-device.qml 0.0.0.0:4242
//   qorejs --remote-state <box>:4242 examples/device/proc-app.qml
//
// Everything declared here is on the network: properties can be read, writable ones set, functions
// called, by any client. So there is no `readFile(path)`: declare what you mean to publish, not a way
// to get anything. What starts with `_` stays here, and so does what JSON cannot say, such as the
// Timer below (docs/tui/15-device-state.md).
import QtQml

QtObject {
    id: root

    objectName: "ProcHost"          // the proxy TYPE name clients see

    // --- Read once ---
    property string hostname: QSysInfo.machineHostName()
    property string kernel: QSysInfo.kernelType() + " " + QSysInfo.kernelVersion()
    property string arch: QSysInfo.currentCpuArchitecture()

    // --- live vitals ---
    property real uptimeSeconds: 0
    property real load1: 0
    property real load5: 0
    property int memTotalKb: 0
    property int memAvailableKb: 0
    property real memUsedPercent: 0
    property real cpuTempC: -1          // -1 = no thermal zone on this host
    property int processCount: 0

    // Once when it gets low, not with every poll.
    signal memoryLow(int availableKb, int totalKb)
    property bool _lowFired: false
    property int lowWaterKb: 200 * 1024     // writable: a client may retune it

    // --- For clients ---
    function refresh() { root._poll(); return root.uptimeSeconds }
    function thermalZone() { return root._zone || "(none)" }

    // --- For this file only ---
    property string _zone: ""

    function _readText(path) {
        var f = new QFile(path);
        if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) return "";
        var s = String(f.readAll());
        f.close();
        return s;
    }

    // atEnd() is true from the start in /proc: readAll().
    function _poll() {
        var up = root._readText("/proc/uptime").split(" ");
        if (up.length) root.uptimeSeconds = parseFloat(up[0]) || 0;

        var la = root._readText("/proc/loadavg").split(" ");
        if (la.length >= 3) {
            root.load1 = parseFloat(la[0]) || 0;
            root.load5 = parseFloat(la[1]) || 0;
            var procs = (la[3] || "").split("/");        // "1/234" running/total
            root.processCount = parseInt(procs[1], 10) || 0;
        }

        var mem = root._readText("/proc/meminfo").split("\n");
        var total = 0, avail = 0;
        for (var i = 0; i < mem.length; i++) {
            var m = mem[i].match(/^(MemTotal|MemAvailable):\s+(\d+)/);
            if (!m) continue;
            if (m[1] === "MemTotal") total = parseInt(m[2], 10);
            else avail = parseInt(m[2], 10);
            if (total && avail) break;
        }
        if (total) {
            root.memTotalKb = total;
            root.memAvailableKb = avail;
            root.memUsedPercent = 100 * (1 - avail / total);
            if (avail < root.lowWaterKb && !root._lowFired) {
                root._lowFired = true;
                root.memoryLow(avail, total);
            } else if (avail >= root.lowWaterKb) {
                root._lowFired = false;             // re-arm once it recovers
            }
        }

        if (root._zone) {
            var t = parseFloat(root._readText(root._zone));
            // Kernels report milli-degrees; some report degrees already.
            root.cpuTempC = t > 1000 ? t / 1000 : t;
        }
    }

    // An object, so the server does not publish it.
    property var _tick: Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: root._poll()
    }

    Component.onCompleted: {
        // Pick a thermal zone if the host has one (a Pi/CM4 does; a VM may not).
        var zones = Fs.glob("/sys/class/thermal/thermal_zone*/temp");
        if (zones.length) root._zone = zones[0];
        root._poll();
        console.log("proc-device: publishing", hostname, kernel,
                    root._zone ? "(thermal: " + root._zone + ")" : "(no thermal zone)");
    }
}
