// The settings of a device: ONE instance, whoever looks at it. It has what is saved, and only
// save() changes that, after a look at all of it. A device writes a file and restarts its
// network where `_restart` only waits.
import QtQml

QtObject {
    readonly property string name: _saved.name
    readonly property int interval: _saved.interval         // minutes
    readonly property bool dhcp: _saved.dhcp
    readonly property string address: _saved.address
    readonly property string mask: _saved.mask
    readonly property string gateway: _saved.gateway
    readonly property bool restarting: _restart.running

    property var _saved: ({ name: "boiler-room", interval: 10, dhcp: true,
                            address: "192.168.1.20", mask: "255.255.255.0", gateway: "192.168.1.1" })
    property Timer _restart: Timer { interval: 2000 }

    // What would be wrong with these changes: { name of the setting: why }.
    function check(changes) {
        var next = _with(changes), wrong = {};
        if (!/^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/i.test(next.name))
            wrong.name = "Letters, digits and hyphens, 63 at most.";
        if (!(next.interval >= 1 && next.interval <= 1440 && next.interval % 1 === 0))
            wrong.interval = "A whole number from 1 to 1440.";
        if (next.dhcp) return wrong;                        // then nobody needs the rest

        var address = _number(next.address), mask = _number(next.mask), gateway = _number(next.gateway);
        if (isNaN(address)) wrong.address = "Four numbers up to 255, such as 192.168.1.20.";
        if (isNaN(gateway)) wrong.gateway = "Four numbers up to 255, such as 192.168.1.1.";
        else if (!isNaN(address) && (address & mask) !== (gateway & mask))
            wrong.gateway = "Not in the same network as the address.";
        return wrong;
    }
    // Saves all of them or, if check() finds something, none. Returns what it found.
    function save(changes) {
        var wrong = check(changes);
        if (Object.keys(wrong).length === 0) {
            _saved = _with(changes);
            _restart.restart();
        }
        return wrong;
    }

    function _with(changes) {
        var next = {};
        Object.keys(_saved).forEach(key => next[key] = key in changes ? changes[key] : _saved[key]);
        next.interval = Number(next.interval);              // a page has text
        return next;
    }
    function _number(address) {
        var parts = /^\d{1,3}(\.\d{1,3}){3}$/.test(address) ? address.split(".") : [NaN];
        return parts.reduce((all, part) => part < 256 ? all * 256 + Number(part) : NaN, 0);
    }
}
