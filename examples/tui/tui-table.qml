import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1

        Label { text: "Process List"; Tui.fillWidth: true }

        Table {
            id: tbl
            focus: true
            Tui.fillWidth: true
            Tui.flexGrow: 1
            columns: [
                { header: "PID",    width: 8,  key: "pid" },
                { header: "USER",   width: 10, key: "user" },
                { header: "CPU%",   width: 6,  key: "cpu" },
                { header: "MEM%",   width: 6,  key: "mem" },
                { header: "COMMAND", width: 30, key: "cmd" }
            ]
            model: [
                { pid: "1",    user: "root",  cpu: "0.0", mem: "0.1", cmd: "/sbin/init" },
                { pid: "42",   user: "root",  cpu: "1.2", mem: "3.4", cmd: "systemd-journald" },
                { pid: "128",  user: "denis", cpu: "5.6", mem: "12.3", cmd: "qorejs tui-table.qml" },
                { pid: "256",  user: "denis", cpu: "0.3", mem: "2.1", cmd: "bash" },
                { pid: "512",  user: "www",   cpu: "2.1", mem: "8.7", cmd: "nginx: worker" },
                { pid: "1024", user: "redis", cpu: "0.8", mem: "4.5", cmd: "redis-server" },
                { pid: "2048", user: "denis", cpu: "15.3", mem: "22.1", cmd: "node server.js" },
                { pid: "4096", user: "root",  cpu: "0.1", mem: "0.5", cmd: "sshd" }
            ]
            onAccepted: {
                status.text = "Selected: " + tbl.currentItem.cmd + " (PID " + tbl.currentItem.pid + ")";
            }
        }

        Label { id: status; text: "Up/Down to navigate, Enter to select"; Tui.fillWidth: true }
    }
}
