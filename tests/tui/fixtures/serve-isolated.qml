import QtQml
import Tui

// Served document for test-serve-multiclient.sh. Each connection gets its own
// Session (engine), so the engine-global counter this document bumps must read 1
// for EVERY client — under a shared engine the second client would render 2.
// Renders the count so a scripted peer can grep it out of the ANSI stream.
Screen {
    id: screen
    signal done()

    property int seq: 0

    Label { text: "SEQ=" + screen.seq }

    Component.onCompleted: {
        // The engine global object (V4 has no globalThis, quirk #32).
        var g = (function () { return this })();
        g.__served = (g.__served || 0) + 1;
        screen.seq = g.__served;
    }

    onKeyPressed: (key, text) => { if (text === "q") screen.done() }
    onInterrupted: screen.done()
}
