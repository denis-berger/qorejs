import QtQml
import "tickets.js" as Data

// The state every tab shares (test-wui-shared-state.sh): one instance per server.
QtObject {
    id: root
    readonly property string instance: String(Math.random())
    property int count: _rows.length
    property int level: 0
    property var _rows: Data.first()        // `_`: not on the interface
    signal changed(string what, int id)

    onLevelChanged: if (level > 10) level = 10

    function find(filter) { return _rows.filter(r => r.title.indexOf(filter) >= 0) }
    function add(title) {
        var id = _rows.length + 1;
        _rows = _rows.concat([{ id: id, title: title }]);
        changed("added", id);
        return id;
    }
    function slow(n) { return new Promise(resolve => setTimeout(() => resolve(n * 2), 20)) }
    function never() { return new Promise(() => {}) }
    function broken() { throw new Error("no such table") }
    function slowBroken() { return Promise.reject(new Error("timed out")) }
}
