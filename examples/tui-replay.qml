import QtQml
import Tui

// Companion UI for tui-replay.js: a single focused Input. The JS driver loads
// this via Qt.createComponent, scripts keystrokes through the Screen's tty
// test hooks, and prints inspect() — the rendered cell grid — at each step.
// Pure Tui + QtQml: no qorejs-only globals, so it also loads under qoreml.
Screen {
    id: root
    Input { id: inp; focus: true }
}
