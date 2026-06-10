import QtQml
import Tui as T

// Model B: a SKINNED Input/TextEdit (delegate path) still drives the real
// hardware terminal cursor.  The host stays canonical (TuiInput/TuiTextEdit),
// so its cursorInfo() runs — but in the delegate path it must offset by the
// internal appearance child's rect, not the host's.  Asserts the emitted frame
// carries CUP at the expected column + blinking-bar DECSCUSR (ESC[5 q) + show.
// Results to stderr.
T.Screen {
    id: root

    // Skin appearance wide enough to hold the cursor; self-sizing (no flexGrow),
    // placed at the host origin so the cursor column equals the caret position.
    property T.Skin sk: T.Skin {
        components: ({ "Input": cWide, "TextEdit": cWide })
        property Component cWide: Component {
            T.Item {
                contentHeight: 1
                contentWidth: 10
                onPaintRequested: function(p) { p.text(0, 0, "..........", -1, -1, 0); }
            }
        }
    }
    skin: sk

    T.Vbox {
        T.Input    { id: inp; focus: true; text: "hi" }   // caret moved to col 2 below
        T.TextEdit { id: ed;  text: "ab" }                 // caret at row0 col0
    }

    property string esc: String.fromCharCode(27)
    function need(cond, msg) {
        if (!cond) { console.error("SKIN_CURSOR FAIL: " + msg); exit(1); }
        console.error("  ok  " + msg);
    }

    function checkInput() {
        var f = root.lastOutputString();
        // Input is the first Vbox row (screen row 1, x=0); caret after "hi" is
        // column index 2 → CUP column 3 (1-based).  Skin appearance must not
        // shift it.
        need(f.indexOf(esc + "[1;3H") >= 0, "skinned Input CUP at row1 col3");
        need(f.indexOf(esc + "[5 q") >= 0,  "skinned Input blinking-bar DECSCUSR");
        need(f.indexOf(esc + "[?25h") >= 0, "skinned Input cursor shown");
        // Move focus to the TextEdit and re-check next tick.
        ed.focus = true;
        tick.start();
    }

    function checkEdit() {
        var f = root.lastOutputString();
        // TextEdit is the second Vbox row (screen row 2, x=0); caret at col 0
        // → CUP column 1.
        need(f.indexOf(esc + "[2;1H") >= 0, "skinned TextEdit CUP at row2 col1");
        need(f.indexOf(esc + "[5 q") >= 0,  "skinned TextEdit blinking-bar DECSCUSR");
        console.error("SKIN_CURSOR_OK");
        exit(0);
    }

    Component.onCompleted: {
        inp.cursorPosition = 2;   // move caret to end of "hi"
        setTimeout(checkInput, 60);
    }
    Timer { id: tick; interval: 60; onTriggered: checkEdit() }
    Timer { interval: 5000; running: true; onTriggered: { console.error("SKIN_CURSOR FAIL timeout"); exit(1); } }
}
