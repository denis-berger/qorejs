// A thermostat: ONE instance, whoever looks at it. All of it is here, also the limits and the
// decision to heat, so it goes on working when nobody has a page open. The room is made up: a
// device has a sensor and a relay in place of `_room` and `_relay`.
import QtQml

QtObject {
    id: root
    // °C. Mirrored in tenths, so that a browser hears only of a change it can show.
    readonly property real temperature: Math.round(_room * 10) / 10
    readonly property bool heating: _relay
    readonly property string doing: !enabled ? "Off" : heating ? "Heating" : "Warm enough"
    property real target: 21
    property bool enabled: true

    // A slider has limits, too, but a page is not the place to rely on.
    onTargetChanged: {
        target = Math.min(30, Math.max(5, Math.round(target * 2) / 2));
        _decide();
    }
    onEnabledChanged: _decide()

    property real _room: 18.5
    property bool _relay: false

    // On below the target and off above it. In between it stays as it is, or the relay would
    // never rest.
    function _decide() {
        if (!enabled || _room > target + 0.2) _relay = false;
        else if (_room < target - 0.2) _relay = true;
    }

    // Once a second: some heat comes in, and some goes out to where it is 12 °C.
    property Timer _clock: Timer {
        interval: 1000; repeat: true; running: true; triggeredOnStart: true
        onTriggered: {
            root._room += (root._relay ? 0.25 : 0) - (root._room - 12) * 0.01;
            root._decide();
        }
    }
}
