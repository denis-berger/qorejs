// Pure-QML reimplementation of Tui.Stack, built on the base Item.
// A content switcher: exactly one child (currentIndex) is visible; the rest
// are hidden (display:none in Yoga, so they take no layout space). Compare
// src/tui/widgets/tui-layout.cpp TuiStack — same currentIndex/count semantics.
import Tui 1.0
import QtQml

Item {
    id: root

    property int currentIndex: 0
    readonly property int count: children.length

    function _applyStates() {
        for (var i = 0; i < children.length; ++i)
            children[i].visible = (i === currentIndex);
        requestLayout();
    }

    onCurrentIndexChanged: _applyStates()
    Component.onCompleted: _applyStates()
}
