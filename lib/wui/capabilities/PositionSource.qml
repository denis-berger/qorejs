// The browser's position (navigator.geolocation) as a document element
// (plans/020-wui.md §9.12a) — Qt's PositionSource names (QtPositioning), the
// subset a browser can supply.
//
//   PositionSource {
//       id: gps
//       active: logging                          // watches while true
//       updateInterval: 2000                     // at most one report per 2 s
//       onPositionChanged: if (position.coordinate.isValid) page.add(position)
//   }
//   Text { text: gps.position.coordinate.latitude.toFixed(5) }
//
// active       config: the browser watches only while true (the permission
//              prompt comes with the first activation, §9.12a rule 7);
//              start() / stop() set it
// updateInterval  ms between reports, at least (0: every fix the browser has)
// preferredPositioningMethods  SatellitePositioningMethods (or All, the
//              default) asks the browser for high accuracy (GPS); NonSatellite
//              does not
// position     readonly, Qt's Position shape: coordinate { latitude,
//              longitude, altitude, isValid, distanceTo(other) },
//              horizontalAccuracy, verticalAccuracy (m), speed (m/s),
//              direction (degrees), timestamp (a Date, null before the first
//              fix). What the browser does not know is NaN — no validity
//              flags beyond coordinate.isValid. Kept while disconnected or
//              hidden: judge its age by timestamp (§9.12a rule 10).
// valid        Qt's name for `available`
// update(timeout) — one fix now, a Promise resolving with the new position
//              (Qt's update() is void). Works while inactive too.
//
// A hidden page reports `available` false with reason "hidden" — browsers
// stop watching in a background tab, and a frozen position must not look
// current (§9.12a rule 13). Errors: reason "denied" (permission),
// "position-unavailable", "timeout".
//
// A state element: on a broadcast page (N phones, one document) it is
// refused — permission "unavailable", reason "broadcast", no browser is asked
// (§9.12a rule 14).
//
// Needs a secure context (https, or localhost): over plain http the element
// reports permission "unavailable", reason "insecure".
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
