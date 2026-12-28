// A screen for test-wui-screen.sh: says who looks at it, counts keys, and ends in several ways.
import QtQml
import Tui

Screen {
    id: root

    property string principal
    property int keys: 0
    readonly property string near: require("./wui-screen-near.js").text

    Label { text: `for ${root.principal || "nobody"}, ${root.near}, ${root.keys} keys, ${root.columns} columns` }

    onKeyPressed: (key, text) => {
        root.keys++;
        if (text === "q") Qt.quit();
        if (text === "x") Qt.exit(3);
    }
    Component.onCompleted: if (Sys.getenv("QOREJS_TEST_AT_ONCE")) Qt.quit()
}
