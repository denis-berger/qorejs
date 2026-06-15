import QtQml
import Tui
import TuiQml as Q

// The new default-skin twins are host-reading appearances: applying
// DefaultSkin must render the HOST widget's live state (not the twin's empty
// defaults). Proves RadioButton/SelectionList/Tree twins read `host`.

Screen {
    id: root
    skin: Q.DefaultSkin {}

    Vbox {
        RadioSet {
            focus: true
            RadioButton { text: "Red" }
            RadioButton { text: "Green" }
        }
        SelectionList { focus: true; model: ["Apple", "Banana"] }
        Tree {
            focus: true
            model: [ { label: "src", expanded: true, children: [ { label: "main.cpp" } ] } ]
        }
    }

    function has(s) { return root.inspect().indexOf(s) >= 0; }

    Component.onCompleted: {
        // RadioButton twin reflects host text + the set's initial selection.
        if (!has("(•) Red") || !has("( ) Green")) {
            console.error("FAIL: radio twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        // SelectionList twin reflects host model + checkbox glyphs.
        if (!has("[ ] Apple") || !has("[ ] Banana")) {
            console.error("FAIL: selectionlist twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        // Tree twin reflects host's flattened expanded model.
        if (!has("▾ src") || !has("main.cpp")) {
            console.error("FAIL: tree twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        console.error("SKIN_HOSTREAD_OK");
        Qt.exit(0);
    }
}
