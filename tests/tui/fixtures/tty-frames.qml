import QtQml
import Tui

// For test-tui-tty.sh: ten full frames, one letter each. A signal handler, so that a
// signal does not end the process but the write() it is in.
Screen {
    id: s
    property int n: 0

    Canvas { id: c; Tui.fillWidth: true; Tui.fillHeight: true }
    Timer {
        interval: 30
        repeat: true
        running: s.n < 10
        onTriggered: {
            s.n++
            for (let r = 0; r < c.height; r++)
                c.drawText(0, r, String.fromCharCode(64 + s.n).repeat(c.width), 0x102030 * (s.n % 8), -1)
        }
    }
    Component.onCompleted: onSignal("SIGUSR1", function() {})
}
