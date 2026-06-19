import QtQml
import Tui

// RadioSet programmatic API (no key input): pre-checked initial selection,
// direct `checked = true` enforcing exclusivity through the set, and
// setCurrentIndex flipping the checked sibling. Complements the key-driven
// test-tui-radio.sh, which never touches these paths.

Screen {
    id: root

    RadioSet {
        id: rs
        RadioButton { id: a; text: "A" }
        RadioButton { id: b; text: "B"; checked: true }   // pre-checked, NOT first
        RadioButton { id: c; text: "C" }
    }

    Component.onCompleted: {
        // Initial selection honors the pre-checked (non-first) child.
        if (rs.currentIndex !== 1 || rs.currentValue !== "B" ||
            a.checked || !b.checked || c.checked) {
            console.error("FAIL: initial ix=" + rs.currentIndex + " val=" + rs.currentValue +
                          " a=" + a.checked + " b=" + b.checked + " c=" + c.checked);
            Qt.exit(1);
        }

        // A direct programmatic check must deselect the siblings AND update the
        // set's currentIndex/currentValue (the fix: setChecked routes through
        // the enclosing set).
        c.checked = true;
        if (!c.checked || a.checked || b.checked ||
            rs.currentIndex !== 2 || rs.currentValue !== "C") {
            console.error("FAIL: programmatic a=" + a.checked + " b=" + b.checked +
                          " c=" + c.checked + " ix=" + rs.currentIndex);
            Qt.exit(1);
        }

        // setCurrentIndex selects the radio and flips the checked state.
        rs.currentIndex = 0;
        if (!a.checked || b.checked || c.checked || rs.currentValue !== "A") {
            console.error("FAIL: setCurrentIndex a=" + a.checked + " val=" + rs.currentValue);
            Qt.exit(1);
        }

        console.error("RADIO_API_OK");
        Qt.exit(0);
    }
}
