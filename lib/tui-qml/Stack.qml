// Stack in QML: one page is seen, the others take no room. Other than in lib/tui/tui-layout.cpp the
// pages are those there are when it is complete.
import Tui
import QtQml

Item {
    id: root

    property int currentIndex: 0
    readonly property int count: _pages.length
    property var _pages: []

    function _applyStates() {
        for (var i = 0; i < _pages.length; ++i)
            _pages[i].visible = (i === currentIndex);
        requestLayout();
    }

    onCurrentIndexChanged: _applyStates()
    Component.onCompleted: {
        var pages = [];
        for (var i = 0; i < children.length; ++i)
            if (!(children[i] instanceof Repeater) && !(children[i] instanceof Popup))
                pages.push(children[i]);
        _pages = pages;
        _applyStates();
    }
}
