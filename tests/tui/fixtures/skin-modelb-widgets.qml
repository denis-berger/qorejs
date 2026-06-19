import QtQml
import Tui as T

// Model B: every one of the 9 visual widgets resolves a custom Skin appearance.
// The skin maps each widget name to an Item that paints a distinct 3-char tag
// (absent from any default look), so finding the tag in inspect() proves the
// widget engaged the delegate path and used the skin's Component (not its own
// C++ paint).  Results to stderr so the alt-screen frame is not corrupted.
T.Screen {
    id: root

    property T.Skin sk: T.Skin {
        components: ({
            "Label":    cLabel,    "Button":  cButton,  "Checkbox": cCheckbox,
            "Progress": cProgress, "Spinner": cSpinner, "List":     cList,
            "Table":    cTable,    "Input":   cInput,   "TextEdit": cTextEdit
        })
        property Component cLabel:    Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#LBL",-1,-1,0) } }
        property Component cButton:   Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#BTN",-1,-1,0) } }
        property Component cCheckbox: Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#CHK",-1,-1,0) } }
        property Component cProgress: Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#PRG",-1,-1,0) } }
        property Component cSpinner:  Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#SPN",-1,-1,0) } }
        property Component cList:     Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#LST",-1,-1,0) } }
        property Component cTable:    Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#TBL",-1,-1,0) } }
        property Component cInput:    Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#INP",-1,-1,0) } }
        property Component cTextEdit: Component { T.Item { contentHeight: 1; contentWidth: 5; onPaintRequested: p => p.text(0,0,"#TXE",-1,-1,0) } }
    }

    skin: sk

    T.Vbox {
        T.Label    { text: "x" }
        T.Button   { text: "x" }
        T.Checkbox { text: "x" }
        T.Progress { value: 0.5 }
        T.Spinner  { running: false }
        T.List     { model: ["a", "b"] }
        T.Table    { columns: [{ header: "H", width: 4, key: "k" }]; model: [{ k: "v" }] }
        T.Input    { text: "x" }
        T.TextEdit { text: "x" }
    }

    function has(s) { return root.inspect().indexOf(s) >= 0; }
    function need(cond, msg) {
        if (!cond) { console.error("SKIN_WIDGETS FAIL: " + msg + "\n" + root.inspect()); exit(1); }
        console.error("  ok  " + msg);
    }

    Component.onCompleted: {
        need(has("#LBL"), "Label uses skin appearance");
        need(has("#BTN"), "Button uses skin appearance");
        need(has("#CHK"), "Checkbox uses skin appearance");
        need(has("#PRG"), "Progress uses skin appearance");
        need(has("#SPN"), "Spinner uses skin appearance");
        need(has("#LST"), "List uses skin appearance");
        need(has("#TBL"), "Table uses skin appearance");
        need(has("#INP"), "Input uses skin appearance");
        need(has("#TXE"), "TextEdit uses skin appearance");
        console.error("SKIN_WIDGETS_OK");
        exit(0);
    }
}
