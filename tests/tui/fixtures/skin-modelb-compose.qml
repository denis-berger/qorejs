import QtQml
import Tui as T

// Model B: composability + internal-child hiding on the state-rich four
// (List/Table/Input/TextEdit).  Each widget gets a skin (so the delegate path
// engages) AND one author Label child.  Asserts: the skin chrome renders, the
// author child renders beside it, and the internal appearance child is hidden
// from the QML `children` list (length counts only the author child, which is
// at index 0).  Results to stderr.
T.Screen {
    id: root

    property T.Skin sk: T.Skin {
        components: ({
            "List": cTag, "Table": cTag, "Input": cTag, "TextEdit": cTag
        })
        // One shared appearance painting a 3-char tag from the host context.
        property Component cTag: Component {
            T.Item {
                contentHeight: 1
                contentWidth: 3
                onPaintRequested: function(p) { p.text(0, 0, ">>>", -1, -1, 0); }
            }
        }
    }

    skin: sk

    T.Vbox {
        T.List     { id: wList;  model: ["a"];                                  T.Label { text: "La" } }
        T.Table    { id: wTable; columns: [{header:"H",width:3,key:"k"}]; model: [{k:"v"}]; T.Label { text: "Ta" } }
        T.Input    { id: wInput; text: "i";                                     T.Label { text: "Ia" } }
        T.TextEdit { id: wEdit;  text: "t";                                     T.Label { text: "Ea" } }
    }

    function has(s) { return root.inspect().indexOf(s) >= 0; }
    function need(cond, msg) {
        if (!cond) { console.error("SKIN_COMPOSE FAIL: " + msg + "\n" + root.inspect()); exit(1); }
        console.error("  ok  " + msg);
    }

    Component.onCompleted: {
        var snap = root.inspect();
        // Skin chrome present at least once (delegate path engaged on all four).
        need(has(">>>"), "skin chrome renders");
        // Author children render beside the chrome.
        need(has("La"), "List author child renders");
        need(has("Ta"), "Table author child renders");
        need(has("Ia"), "Input author child renders");
        need(has("Ea"), "TextEdit author child renders");

        // Internal appearance child hidden from the QML children list: each
        // widget has exactly one author child (its Label), at index 0.
        var widgets = [["List", wList, "La"], ["Table", wTable, "Ta"],
                       ["Input", wInput, "Ia"], ["TextEdit", wEdit, "Ea"]];
        for (var i = 0; i < widgets.length; ++i) {
            var name = widgets[i][0], w = widgets[i][1], txt = widgets[i][2];
            need(w.children.length === 1, name + " children.length === 1 (appearance hidden)");
            need(w.children[0].text === txt, name + " author child is at children[0]");
        }

        console.error("SKIN_COMPOSE_OK");
        exit(0);
    }
}
