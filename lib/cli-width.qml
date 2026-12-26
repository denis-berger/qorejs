import QtQml
import Tui

// What cli.js asks for the cells a text takes on a terminal.
QtObject {
    function width(text) { return Render.textWidth(text) }
}
