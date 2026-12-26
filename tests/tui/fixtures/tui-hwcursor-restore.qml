import QtQml
import Tui

// Renders briefly then exits; RawMode teardown must reset the DECSCUSR cursor
// shape to default (ESC[0 q) so a bar/block cursor doesn't leak into the shell.

Screen {
    id: root
    Input { focus: true; text: "hi" }
    Component.onCompleted: setTimeout(function() { exit(0); }, 80);
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
