// A device that names its own web UI (plans/020-wui.md §11.1, page source 2):
// `_webRoot` resolves against THIS file's directory, and its `_` prefix keeps
// it off the wire. Used by tests/tui/test-wui-rung0.sh.
import QtQml

QtObject {
    objectName: "WuiFixture"
    property string _webRoot: "wui-web"
    property int counter: 0
}
