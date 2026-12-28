// A bicycle ride nobody takes, for examples that ask where the visitor is: it stands in a
// pane for navigator.geolocation. The real one is out of reach there, and has to stay so: a
// document may come from a link somebody was sent, and the visitor's position is not its
// business (site.js gives the iframe no `geolocation`).
(function () {
    "use strict";
    const PARK = { latitude: 51.4769, longitude: -0.0005, radius: 180 };       // metres
    const SPEED = 5.5, METRES = 111320;         // m/s; metres to a degree of latitude
    const start = Date.now();

    function position() {
        const now = Date.now(), angle = SPEED * (now - start) / 1000 / PARK.radius;
        const north = PARK.radius * Math.cos(angle), east = PARK.radius * Math.sin(angle);
        return {
            timestamp: now,
            coords: {
                latitude: PARK.latitude + north / METRES,
                longitude: PARK.longitude + east / (METRES * Math.cos(PARK.latitude * Math.PI / 180)),
                accuracy: 5 + 3 * Math.random(),
                altitude: 40 + 6 * Math.cos(angle), altitudeAccuracy: 4,
                heading: (angle * 180 / Math.PI + 90) % 360, speed: SPEED + Math.random() - 0.5
            }
        };
    }
    const geolocation = {
        getCurrentPosition: (found) => { setTimeout(() => found(position()), 300); },
        watchPosition: (found) => setInterval(() => found(position()), 1000),
        clearWatch: (id) => clearInterval(id)
    };
    Object.defineProperty(navigator, "geolocation", { value: geolocation });
    const query = navigator.permissions && navigator.permissions.query;
    if (query) navigator.permissions.query = function (what) {
        return what && what.name === "geolocation" ? Promise.resolve({ state: "granted", onchange: null })
                                                   : query.call(navigator.permissions, what);
    };
})();
