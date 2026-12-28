// The processes that need the most memory, in a terminal: a real one, or the one in the page
// of app.qml.
//
//   qorejs examples/wui/terminal/Processes.qml
import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    signal picked(var process)
    signal started(var process)
    signal ended(var process)

    property var known: null            // pid -> { pid, name, kb }, once read
    property real memory: 0             // used, 0 to 1
    property string load: ""

    function read(path) {
        var f = new QFile(path);
        if (!f.open(QIODevice.ReadOnly)) return "";
        var text = String(f.readAll());
        f.close();
        return text;
    }
    function number(text, key) { return Number((new RegExp(key + ":\\s*(\\d+)").exec(text) || [0, 0])[1]); }

    function look() {
        var info = read("/proc/meminfo"), now = {}, before = known;
        memory = 1 - number(info, "MemAvailable") / number(info, "MemTotal");
        load = read("/proc/loadavg").split(" ").slice(0, 3).join("  ");
        Fs.list("/proc").filter(name => /^\d+$/.test(name)).forEach(pid => {
            var status = read("/proc/" + pid + "/status");
            if (status) now[pid] = { pid: pid, name: status.slice(6, status.indexOf("\n")), kb: number(status, "VmRSS") };
        });
        known = now;
        table.model = Object.values(now).sort((a, b) => b.kb - a.kb).slice(0, 100)
            .map(p => ({ pid: p.pid, name: p.name, size: (p.kb / 1024).toFixed(1).padStart(8) }));
        if (!before) return;
        Object.keys(now).filter(pid => !before[pid]).forEach(pid => started(now[pid]));
        Object.keys(before).filter(pid => !now[pid]).forEach(pid => ended(before[pid]));
    }
    Component.onCompleted: look()
    Timer { interval: 2000; repeat: true; running: true; onTriggered: root.look() }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Hbox {
            spacing: 1
            Tui.fillWidth: true
            Label { text: "Memory" }
            Progress { Tui.flexGrow: 1; value: root.memory; showPercent: true }
            Label { text: " Load " + root.load }
        }
        Table {
            id: table
            focus: true
            Tui.fillWidth: true
            Tui.flexGrow: 1
            columns: [
                { header: "PID", width: 8, key: "pid" },
                { header: "    MB", width: 9, key: "size" },
                { header: "Name", width: Math.max(10, root.columns - 21), key: "name" }
            ]
            onAccepted: root.picked({ pid: currentItem.pid, name: currentItem.name,
                command: root.read("/proc/" + currentItem.pid + "/cmdline").replace(/\0/g, " ").trim() || "[" + currentItem.name + "]" })
        }
    }
}
