import QtQml
import Tui

// Headless proof of the runtime placement flip (plans/011-tui-terminal-abstraction
// §5): an InlineRegion takes the whole terminal, floats a Popup while it holds
// it — which it refuses to do inline — and hands it back. Run under
// QOREJS_TTY=buffer, so ttyCapturedOutput() carries the raw alt-screen bytes.
InlineRegion {
    id: root
    regionHeight: 2

    property string fails: ""
    function check(cond, why) { if (!cond) root.fails += why + "; " }

    Label { id: body; text: "inline" }

    Popup {
        id: pop
        modal: true
        Label { text: "POPUP" }
    }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            root.check(!root.fullscreen, "started fullscreen")
            root.check(root.rows > 0, "no rows")

            var before = root.ttyCapturedOutput()

            // --- take the terminal ---
            root.fullscreen = true
            root.check(root.fullscreen, "flip to fullscreen ignored")
            root.check(root.ttyCapturedOutput().indexOf("[?1049h") >= 0,
                       "no alt-screen enter")

            // Overlays are a terminal capability now: refused inline, allowed
            // once the region owns the screen.
            pop.open = true
            root.check(pop.open, "Popup refused while fullscreen")

            // Region == terminal while fullscreen (no prompt-line clamp).
            root.check(root.inspect().length > 0, "inspect empty")

            // log() has no scrollback to scroll into; it must be held, not
            // written over the modal's frame.
            var mark = root.ttyCapturedOutput().length
            root.log("HELD-LINE")
            root.check(root.ttyCapturedOutput().indexOf("HELD-LINE") < 0,
                       "log leaked onto the alt-screen")

            // --- hand it back ---
            pop.open = false
            root.fullscreen = false
            root.check(!root.fullscreen, "flip back ignored")
            root.check(root.ttyCapturedOutput().indexOf("[?1049l") >= 0,
                       "no alt-screen restore")

            deferred.start()
        }
    }

    // The held line is replayed on the way back; the redraw is scheduled, so
    // read the capture one turn later.
    Timer {
        id: deferred
        interval: 50
        onTriggered: {
            root.check(root.ttyCapturedOutput().indexOf("HELD-LINE") >= 0,
                       "held log line never replayed")
            console.error(root.fails === "" ? "PLACEMENT_OK"
                                            : "PLACEMENT_FAIL " + root.fails)
            Qt.quit()
        }
    }
}
