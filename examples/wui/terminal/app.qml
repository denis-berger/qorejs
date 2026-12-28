// Terminals in a page. The upper one shows a screen made with Tui, the same one that
// `qorejs examples/wui/terminal/Processes.qml` shows in a real terminal. The lower one shows
// lines of text with colors, as they would come from a log or a serial port.
//
//   qorejs --serve-web examples/wui/terminal/app.qml --web-root examples/wui/terminal/web
//
// Reads /proc, so Linux only.
import QtQml
import Wui

Page {
    id: page
    title: "Processes on " + QSysInfo.machineHostName()
    stylesheets: ["terminal-app.css"]

    property var picked: null

    H1 { text: page.title }

    Terminal { id: screen; attrs: ({ "aria-label": "Processes" }) }
    // `import Tui` has a Label and a Button, too: its screens go into files of their own.
    Processes {
        ttyDevice: screen.device
        onPicked: (process) => page.picked = process
        onStarted: (process) => log.write("\x1b[32mstarted\x1b[0m " + process.name + " \x1b[2m" + process.pid + "\x1b[0m\n")
        onEnded: (process) => log.write("\x1b[31mended\x1b[0m   " + process.name + " \x1b[2m" + process.pid + "\x1b[0m\n")
    }
    P {
        text: page.picked ? "" : "Enter on a line shows its command here."
        Code { visible: !!page.picked; text: page.picked ? page.picked.command : "" }
    }

    H2 { text: "Started and ended" }
    Terminal { id: log; classes: ["log"]; attrs: ({ "aria-label": "Started and ended" }) }

    Component.onCompleted: { screen.focus(); log.write("\x1b[?25lWatching.\n") }
}
