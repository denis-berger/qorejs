import QtQml
import Tui

// A fullscreen Tui Screen driven over a socket instead of the local terminal.
// The host (remote-screen.js) sets `ttyDevice` to a connected QTcpSocket; the
// Screen wraps it in a StreamTty (plans/011-tui-terminal-abstraction.md Slice 2/§7.1),
// so every rendered frame flows out over the socket and every keystroke arrives
// back the same way. The QML element itself is transport-agnostic — it never
// mentions sockets; only `ttyDevice` differs from a local Screen.
//
// This is a LIVE interactive demo, not a static label: a clock + tick counter
// updated by a Timer, and a keyboard-navigable theme picker (List). It proves the
// remote UI is fully functional over the wire — the clock redraws every second,
// the List takes Up/Down/Enter, and a terminal resize re-flows the layout
// in-band (§7.1). (remote-screen.js can serve ANY Screen-rooted .qml via --serve,
// so this is just the default payload.)
//
// Emits `done` on 'q' or Ctrl-C (never Qt.quit — that would kill the whole host
// process; the host tears the Screen down and resumes, the "modal, then resume"
// pattern). Screen.onKeyPressed fires for every key even when a child has focus,
// so 'q' quits reliably.

Screen {
    id: screen
    signal done()

    property string now: "00:00:00"
    property int ticks: 0

    Vbox {
        padding: 1

        Label { markup: "[b][fg=#5fd7ff]remote[/] Tui — live demo[/]" }
        Label { markup: "This UI runs on the [b]host[/]; you drive it over a socket from your terminal." }
        Label { text: "" }
        Label { markup: "clock: [b]" + screen.now + "[/]   ticks: [b]" + screen.ticks + "[/]" }
        Label { text: "" }
        Label { text: "theme (Up/Down, Enter):" }
        List {
            id: themes
            model: ["nord", "dracula", "solarized", "gruvbox", "tokyo-night"]
            focus: true
            onAccepted: chosen.text = "chosen: " + currentItem
        }
        Label { id: chosen; markup: "chosen: [dim](pick one)[/]" }
        Label { text: "" }
        Label { markup: "[dim]q to disconnect · resize your terminal — the host resizes in-band (§7.1)[/]" }
    }

    // Live updates: redraw the clock + bump the tick counter every second.
    Timer {
        interval: 1000; repeat: true; running: true
        onTriggered: {
            screen.now = Qt.formatDateTime(new Date(), "HH:mm:ss")
            screen.ticks = screen.ticks + 1
        }
    }

    onInterrupted: done()                                  // Ctrl-C also ends the session
    onKeyPressed: (key, text) => { if (text === "q") done() }
}
