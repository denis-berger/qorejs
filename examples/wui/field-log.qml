// A log of where a phone has been:
//
//   qorejs --serve-web examples/wui/field-log.qml --web-root examples/wui/web
//   FIELD_LOG=/tmp/field-log.csv qorejs --serve-web …    # also append to a file
//
// The phone tells its position (PositionSource), the device has the track, the distance and the CSV:
// a point for each 10 m, and one with a name for "Mark".
//
// Needs https (QOREJS_TLS_CERT and QOREJS_TLS_KEY; qorejs-ca makes a private CA), or localhost, by
// `adb reverse tcp:4242 tcp:4242`. Not for --broadcast: there is no one position of several phones.
//
//  - active and updateInterval are all there is to set. The browser asks when tracking starts.
//  - distanceTo() is Qt's QGeoCoordinate: the length is computed on the device.
//  - A locked phone stops: the panel says "hidden", and shows how old the last position is.
//  - "Copy CSV" has a Clipboard { copyOnClick }.
import QtQml
import Wui

Page {
    id: page
    title: "field log"
    stylesheets: ["field-log.css"]

    readonly property string file: Sys.getenv("FIELD_LOG")
    readonly property real minStep: 10           // m between track points
    readonly property real maxAccuracy: 50       // m — a vaguer fix is not logged
    property var entries: []                     // [{ seq, t, lat, lon, acc, note }], newest first
    property int seq: 0
    property real distance: 0                    // m along the track
    property var lastPoint: null                 // coordinate of the last track point
    property string note: ""
    property string status: ""
    property real now: Date.now()

    readonly property var fix: gps.position
    readonly property bool hasFix: fix.coordinate.isValid
    readonly property string csv: "time,latitude,longitude,accuracy_m,note\n"
        + entries.slice().reverse().map(e => [new Date(e.t).toISOString(), e.lat.toFixed(6), e.lon.toFixed(6),
                                              Math.round(e.acc), JSON.stringify(e.note)].join(",")).join("\n")

    Timer { interval: 1000; running: true; repeat: true; onTriggered: page.now = Date.now() }

    PositionSource {
        id: gps
        updateInterval: 1000
        onPositionChanged: page.track(position)
    }

    function age(d) {
        if (!d) return "";
        var s = Math.max(0, Math.round((now - d.getTime()) / 1000));
        return s < 60 ? s + " s ago" : Math.floor(s / 60) + " min ago";
    }
    function metres(m) { return m < 1000 ? Math.round(m) + " m" : (m / 1000).toFixed(2) + " km" }

    function add(p, note) {
        var c = p.coordinate;
        var e = { seq: ++seq, t: p.timestamp ? p.timestamp.getTime() : Date.now(), lat: c.latitude,
                  lon: c.longitude, acc: p.horizontalAccuracy, note: note };
        entries = [e].concat(entries).slice(0, 500);
        if (file) {
            var f = new QFile(file);
            var fresh = !f.exists();
            if (f.open(QIODevice.WriteOnly | QIODevice.Append | QIODevice.Text)) {
                if (fresh) f.write("time,latitude,longitude,accuracy_m,note\n");
                f.write([new Date(e.t).toISOString(), e.lat.toFixed(6), e.lon.toFixed(6),
                         Math.round(e.acc), JSON.stringify(note)].join(",") + "\n");
                f.close();
            }
        }
    }

    // Only from positions that are good enough.
    function track(p) {
        if (!gps.active || !p.coordinate.isValid || !(p.horizontalAccuracy <= maxAccuracy)) return;
        if (lastPoint) {
            var d = p.coordinate.distanceTo(lastPoint);
            if (d < minStep) return;
            distance += d;
        }
        lastPoint = p.coordinate;
        add(p, "");
    }

    // The position now, or one asked for.
    function mark() {
        var text = note.trim() || "mark " + (entries.filter(e => e.note).length + 1);
        var put = (p) => { add(p, text); note = ""; status = "marked “" + text + "”"; };
        if (hasFix && gps.available) { put(fix); return; }
        status = "getting a fix…";
        gps.update(15000).then(put, (e) => status = "no fix: " + e.reason);
    }

    Main {
        H1 { text: "Field log" }
        P {
            classes: ["state", gps.available ? "ok" : "off"]
            text: "position " + gps.permission + (gps.reason ? " · " + gps.reason : "")
                  + " · " + (gps.available ? "available" : "not available")
        }

        Section {
            classes: ["panel", "fix"]
            P {
                classes: ["coord"]
                text: page.hasFix ? page.fix.coordinate.latitude.toFixed(5) + ", "
                                    + page.fix.coordinate.longitude.toFixed(5)
                                  : (gps.active ? "waiting for a fix…" : "not tracking")
            }
            Small {
                visible: page.hasFix
                text: "± " + Math.round(page.fix.horizontalAccuracy) + " m"
                      + (isNaN(page.fix.speed) ? "" : " · " + (page.fix.speed * 3.6).toFixed(1) + " km/h")
                      + (isNaN(page.fix.coordinate.altitude) ? "" : " · alt " + Math.round(page.fix.coordinate.altitude) + " m")
                      + " · " + page.age(page.fix.timestamp)
            }
            Div {
                classes: ["bar"]
                Button {
                    classes: gps.active ? ["on"] : []
                    text: gps.active ? "Stop tracking" : "Start tracking"
                    onClicked: gps.active ? gps.stop() : gps.start()
                }
            }
        }

        Section {
            classes: ["panel"]
            Div {
                classes: ["bar"]
                Input {
                    placeholder: "Mark this spot — a note, then Enter"
                    maxLength: 80
                    value: page.note
                    onValueChanged: page.note = value
                    onEnterPressed: page.mark()
                }
                Button { text: "Mark"; onClicked: page.mark() }
            }
            Small { visible: page.status !== ""; text: page.status }
        }

        Section {
            classes: ["panel"]
            H2 {
                text: page.entries.length + (page.entries.length === 1 ? " point" : " points")
                      + " · " + page.metres(page.distance) + " tracked"
            }
            Div {
                classes: ["bar"]
                visible: page.entries.length > 0
                Button {
                    text: "Copy CSV"
                    Clipboard {
                        text: page.csv
                        copyOnClick: true
                        onCopied: (r) => page.status = r.ok ? "copied " + page.entries.length + " points as CSV"
                                                            : "copy failed — " + r.reason
                    }
                }
                Button {
                    text: "Clear"
                    onClicked: { page.entries = []; page.distance = 0; page.lastPoint = null; page.status = "" }
                }
                Small { visible: page.file !== ""; text: "also appended to " + page.file }
            }
            Table {
                visible: page.entries.length > 0
                Thead { Tr { Th { text: "Time" } Th { text: "Position" } Th { text: "±" } Th { text: "Note" } } }
                Tbody {
                    Repeater {
                        model: page.entries
                        keyField: "seq"
                        delegate: Tr {
                            classes: modelData.note ? ["marked"] : []
                            Td { text: new Date(modelData.t).toTimeString().slice(0, 8) }
                            Td { text: modelData.lat.toFixed(5) + ", " + modelData.lon.toFixed(5) }
                            Td { classes: ["num"]; text: Math.round(modelData.acc) + " m" }
                            Td { text: modelData.note }
                        }
                    }
                }
            }
        }
    }
}
