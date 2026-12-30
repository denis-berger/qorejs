import QtQml
import Tui

// For test-serve-multiclient.sh: counts in a global variable, which is 1 for each client as long as
// each has an engine of its own.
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
