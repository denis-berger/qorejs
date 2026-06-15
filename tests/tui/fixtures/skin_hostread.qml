import QtQml
import Tui
import TuiQml as Q

// The default-skin twins are host-reading appearances: applying DefaultSkin
// must render the HOST widget's live state (not the twin's empty defaults).
// Proves every host-only leaf (Label/Button/Checkbox/Progress/Spinner) and the
// newer containers (RadioButton/SelectionList/Tree) read `host`.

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

        // --- host-only leaves: each must paint the host's state ---
        Label    { text: "leaf-label" }
        Button   { text: "leaf-btn" }
        Checkbox { text: "leaf-chk"; checked: true }
        Progress { value: 0.5; showPercent: true }
        Spinner  { running: false }   // frame 0 (Dots[0]) — deterministic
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

        // Leaf twins reflect host state (not empty defaults).
        if (!has("leaf-label")) {
            console.error("FAIL: Label twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        if (!has("leaf-btn")) {
            console.error("FAIL: Button twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        if (!has("leaf-chk")) {
            console.error("FAIL: Checkbox twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        if (!has("50%")) {
            console.error("FAIL: Progress twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }
        // Spinner held at frame 0 renders the first Dots frame.
        if (!has("⠋")) {
            console.error("FAIL: Spinner twin not host-reading\n" + root.inspect());
            Qt.exit(1);
        }

        console.error("SKIN_HOSTREAD_OK");
        Qt.exit(0);
    }
}
