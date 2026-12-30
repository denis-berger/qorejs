import QtQml
import Tui

// Label.markup: [b] [dim] [i] [u] [rev], [fg=#RRGGBB] and [bg=#RRGGBB], ended by [/x] or [/]. `[[` is
// a "[", and what is no tag stays as it is.
//
//   qorejs examples/tui/tui-markup.qml

Screen {
    Vbox {
        padding: 1
        spacing: 0

        Label { text: "Label.markup demo (BBCode → spans)"; fg: 0x00FF00 }
        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
        Label { text: "" }   // spacer

        Label { markup: "[b]bold[/b]   [dim]dim[/dim]   [i]italic[/i]   [u]underline[/u]   [rev]reverse[/rev]" }

        Label { text: "" }
        Label { text: "foreground / background color:"; fg: 0x888888 }
        Label { markup: "[fg=#FF5555]red[/fg]  [fg=#55FF55]green[/fg]  [fg=#5555FF]blue[/fg]  [fg=#FFFF55]yellow[/fg]" }
        Label { markup: "[bg=#2255AA] blue background [/bg]   [bg=#553355] plum background [/bg]" }

        Label { text: "" }
        Label { text: "nesting composes onto one run:"; fg: 0x888888 }
        Label { markup: "[b][fg=#FFB86C]bold amber[/fg][/b]   [u][fg=#8BE9FD]underlined cyan[/fg][/u]" }

        Label { text: "" }
        Label { text: "a realistic log line:"; fg: 0x888888 }
        Label { markup: "[fg=#FF5555][b]ERROR[/b][/fg]  [dim]auth:[/dim] login failed for [fg=#FFB86C]root[/fg] from 10.0.0.5" }

        Label { text: "" }
        Label { text: "escapes & passthrough:"; fg: 0x888888 }
        Label { markup: "literal bracket: [[b] not bold" }
        Label { markup: "[2024-06-30] unknown tags pass through verbatim" }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 15000; running: true; onTriggered: Qt.quit() }
}
