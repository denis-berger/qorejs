import QtQml
import Tui

// C++ Tui.Input inside a ScrollView: the hardware cursor is off (virtual
// surface), so the widget paints a synthetic underline/reverse cursor cell.
//
// Asserts the emitted frame contains SGR underline (;4m) or reverse (;7m),
// proving the painted cursor works.

Screen {
    id: root

    ScrollView {
        Tui.fillWidth: true
        Tui.fillHeight: true
        contentHeight: 10
        Vbox {
            // C++ Input — text "hi", cursor at position 2 (end).  Inside a
            // ScrollView the hardware cursor is suppressed; the synthetic
            // cursor should OR-merge Underline into the cell at col 2.
            Input { id: cppInp; focus: true; text: "hi"; cursorPosition: 2 }
        }
    }

    function need(cond, msg) {
        if (!cond) { console.error("CURSOR_VP FAIL: " + msg); exit(1); return; }
        console.error("  ok  " + msg);
    }

    Component.onCompleted: setTimeout(function() {
        var f = root.lastOutputString();
        // Hardware cursor must be hidden (virtual surface).
        need(f.indexOf("\x1b[?25l") >= 0, "hw cursor hidden on virtual surface");
        // The C++ Input paints "hi" then a synthetic cursor at col 2 —
        // the SGR is compound (ESC[0;4m or ESC[0;7m), so check for ;4m / ;7m.
        need(f.indexOf(";4m") >= 0 || f.indexOf(";7m") >= 0,
             "synthetic cursor attrs in output");
        console.error("CURSOR_VIEWPORT_OK");
        exit(0);
    }, 60);

    Timer { interval: 5000; running: true; onTriggered: { console.error("CURSOR_VP FAIL timeout"); exit(1) } }
}
