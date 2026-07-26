// A NON-synthetic device: real host state read from /proc and /sys, exposed
// over the rung-5 state seam. device.qml next door is a temperature ramp with
// no hardware behind it; this one is what the seam is actually for — a headless
// box publishing its own vitals to whoever renders them.
//
//   qorejs --serve-state examples/device/proc-device.qml 0.0.0.0:4242
//   qorejs --remote-state <box>:4242 examples/device/proc-app.qml
//
// Two things this example is here to demonstrate:
//
//  1. **The metaobject IS the ACL** (§10.7). Everything declared here is
//     network-reachable: a property is readable, a writable one is settable,
//     and a `function` is CALLABLE by any client. So there is deliberately no
//     `function readFile(path)` — it would hand every client an arbitrary-file
//     read. Declare the specific state you mean to publish, never a general
//     mechanism. `_`-prefixed members stay device-internal (never streamed).
//
//  2. **Types decide what streams.** Only wire-serializable scalars are
//     published; the poll Timer below is a `var` property holding an object, so
//     the server drops it (JSON.stringify would choke on it, quirk #26).
//
// Runs under `qorejs --serve-state`, so it uses the qorejs JS globals (QFile) —
// unlike the Tui documents, a device document is not expected to be portable to
// bare qoreml.
import QtQml

QtObject {
    id: root

    objectName: "ProcHost"          // the proxy TYPE name clients see

    // --- identity: read once, never changes (CONSTANT-ish state still streams
    //     via the connect-time dump; there is simply nothing to notify) ---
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

    // Fired once per crossing, not once per poll — an alarm that repeats every
    // tick is noise the client has to debounce.
    signal memoryLow(int availableKb, int totalKb)
    property bool _lowFired: false
    property int lowWaterKb: 200 * 1024     // writable: a client may retune it

    // --- remotely callable (deliberately narrow) ---
    function refresh() { root._poll(); return root.uptimeSeconds }
    function thermalZone() { return root._zone || "(none)" }

    // --- internals: `_` keeps them off the wire ---
    property string _zone: ""

    function _readText(path) {
        var f = new QFile(path);
        if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) return "";
        var s = String(f.readAll());
        f.close();
        return s;
    }

    // /proc files report atEnd() true immediately (quirk #14) — readAll() is
    // the reliable way to get them.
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

    // A `var` property holding an object: dropped by the server's type filter,
    // which is why a device can keep its machinery in plain sight.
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
