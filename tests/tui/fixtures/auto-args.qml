// A device for the auto page (test-wui-rung0.sh): a typed argument.
import QtQml

QtObject {
    objectName: "Mover"
    property string last: "never"
    function move(steps: int) { last = "moved " + steps; return last }
}
