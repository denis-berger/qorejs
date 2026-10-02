// A device whose `_webRoot` names a directory that does not exist: startup must
// FAIL, not fall back to the auto page (tests/tui/test-wui-rung0.sh).
import QtQml

QtObject {
    property string _webRoot: "no-such-web-root"
    property int counter: 0
}
