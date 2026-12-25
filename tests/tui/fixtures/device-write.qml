// Device for test-rung5-write.sh: what a write can turn into on the device.
import QtQml

QtObject {
    id: root
    objectName: "Writable"

    property int temp: 20
    readonly property bool hot: temp > 30       // derived from the written one

    property int level: 0                       // clamped by the device
    onLevelChanged: if (level > 100) level = 100

    property int whole: 0                       // rounded by the property's type
    property string label: ""
}
