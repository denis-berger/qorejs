// The browser's position (navigator.geolocation) under the names of Qt's PositionSource
// (docs/wui/README.md, Capability elements).
//
// active       the browser watches, and asks for permission, only while true
// updateInterval  ms between reports, at least (0: every fix the browser has)
// preferredPositioningMethods  SatellitePositioningMethods or All (the default): high accuracy
// position     Qt's Position: coordinate { latitude, longitude, altitude, isValid,
//              distanceTo(other) }, horizontalAccuracy, verticalAccuracy (m), speed (m/s),
//              direction (degrees), timestamp (a Date, null before the first fix). What the browser
//              does not know is NaN. Kept while disconnected or hidden: judge its age by timestamp
// valid        Qt's name for `available`
// update(timeout)  one fix now, a Promise of the new position; while inactive, too
//
// Errors: reason "denied", "position-unavailable", "timeout". A hidden page is not `available`
// (reason "hidden"): browsers stop watching in the background, and a frozen position must not look
// current. A state element: refused on a broadcast page.
import QtQml

Capability {
    id: src
    hook: "qore.position"
    _stateElement: true

    // Qt's values (QGeoPositionInfoSource::PositioningMethod), as signed ints.
    enum PositioningMethod {
        NoPositioningMethods = 0,
        SatellitePositioningMethods = 255,
        NonSatellitePositioningMethods = -256,
        AllPositioningMethods = -1
    }

    property bool active: false
    property int updateInterval: 0
    property int preferredPositioningMethods: PositionSource.AllPositioningMethods
    readonly property var position: _position
    readonly property bool valid: available

    property var _position: _make(null)

    attrs: ({ "data-active": active && !_refused, "data-interval": updateInterval,
              "data-high-accuracy": (preferredPositioningMethods & 255) !== 0 })

    function start() { active = true; }
    function stop() { active = false; }
    function update(timeout) {
        return _call("update", [timeout || 0]).then((p) => { _position = _make(p); return _position; });
    }

    on_Event: (e) => { if (e && e.name === "position" && !_refused) _position = _make(e.data); }
    on_RefusedChanged: if (_refused)
        console.warn("Wui: PositionSource on a broadcast page stays unavailable (reason \"broadcast\")"
                     + " — one position from several phones has no meaning (plans/020-wui.md §9.12a rule 14)");

    // The browser's fix -> Qt's Position shape.
    function _make(p) {
        var num = (v) => v === null || v === undefined ? NaN : Number(v);
        var c = { latitude: p ? num(p.latitude) : NaN, longitude: p ? num(p.longitude) : NaN,
                  altitude: p ? num(p.altitude) : NaN };
        c.isValid = !isNaN(c.latitude) && !isNaN(c.longitude);
        // Great-circle distance in metres (QGeoCoordinate::distanceTo's mean radius).
        c.distanceTo = function (o) {
            var r = Math.PI / 180, dLat = (o.latitude - c.latitude) * r, dLon = (o.longitude - c.longitude) * r;
            var h = Math.pow(Math.sin(dLat / 2), 2)
                  + Math.cos(c.latitude * r) * Math.cos(o.latitude * r) * Math.pow(Math.sin(dLon / 2), 2);
            return 2 * 6371007.2 * Math.asin(Math.min(1, Math.sqrt(h)));
        };
        return { coordinate: c,
                 horizontalAccuracy: p ? num(p.horizontalAccuracy) : NaN,
                 verticalAccuracy: p ? num(p.verticalAccuracy) : NaN,
                 speed: p ? num(p.speed) : NaN,
                 direction: p ? num(p.direction) : NaN,
                 timestamp: p && p.timestamp ? new Date(p.timestamp) : null };
    }
}
