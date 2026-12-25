// Capability elements (plans/020-wui.md §9.12a), driven by wui-dom-check.js caps
// against a fake navigator: a click-bound Clipboard inside its button, a
// method-form one whose Promise settles, fails or is cut off by a drop, and
// the state each reports (permission / reason / available); a Notification
// asked on click and shown by a method; a SoundEffect locked until a click; a
// PositionSource watching while active, throttled, with a one-shot update().
import QtQml
import Wui

Page {
    id: page
    title: "caps"
    property var lines: []
    function note(s) { lines = lines.concat([s]); }

    Button {
        attrs: ({ "data-k": "copy" })
        text: "copy"
        Clipboard {
            id: bound
            text: "hello"
            copyOnClick: true
            onCopied: (r) => page.note("copied " + JSON.stringify(r))
        }
    }

    Clipboard {
        id: clip
        // every change of the device-side view, in order
        property string view: permission + "/" + reason + "/" + available
        onViewChanged: page.note("view " + view)
    }
    Button {
        attrs: ({ "data-k": "write" })
        text: "write"
        onClicked: clip.writeText("abc").then(
            (v) => page.note("write ok " + JSON.stringify(v)),
            (e) => page.note("write err " + JSON.stringify(e)))
    }

    // Notification: asked from its button's click, shown from another's.
    Button {
        attrs: ({ "data-k": "allow" })
        text: "allow"
        Notification {
            id: note
            requestOnClick: true
            title: "T"; body: "B"; tag: "t1"
            property string view: permission + "/" + reason + "/" + available
            onViewChanged: page.note("nview " + view)
            onActivated: (n) => page.note("activated " + JSON.stringify(n))
        }
    }
    Button {
        attrs: ({ "data-k": "notify" })
        text: "notify"
        onClicked: note.show({ body: "now" }).then(
            (v) => page.note("show ok " + JSON.stringify(v)),
            (e) => page.note("show err " + JSON.stringify(e)))
    }

    // SoundEffect: two loops; unlocked by the first click anywhere.
    SoundEffect {
        id: snd
        source: "beep.wav"; volume: 0.5; loops: 2
        property string view: permission + "/" + reason + "/" + available
        onViewChanged: page.note("sview " + view)
        onPlayingChanged: page.note("playing " + playing)
    }
    Button {
        attrs: ({ "data-k": "play" })
        text: "play"
        onClicked: snd.play().then(
            (v) => page.note("play ok"),
            (e) => page.note("play err " + JSON.stringify(e)))
    }
    Button {
        attrs: ({ "data-k": "stop" })
        text: "stop"
        onClicked: snd.stop()
    }

    // PositionSource: off until toggled; reports throttled to 300 ms.
    PositionSource {
        id: gps
        updateInterval: 300
        property string view: permission + "/" + reason + "/" + available
        onViewChanged: page.note("pview " + view)
        onPositionChanged: if (position.coordinate.isValid)
            page.note("pos " + position.coordinate.latitude + "," + position.coordinate.longitude
                      + " acc " + position.horizontalAccuracy + " speed " + position.speed
                      + " t " + (position.timestamp instanceof Date))
    }
    Button { attrs: ({ "data-k": "gps-on" }); text: "gps"; onClicked: gps.active = !gps.active }
    Button {
        attrs: ({ "data-k": "gps-once" })
        text: "once"
        onClicked: gps.update(1000).then(
            (p) => page.note("update ok " + p.coordinate.latitude
                             + " d=" + Math.round(p.coordinate.distanceTo({ latitude: 48, longitude: 2 }))),
            (e) => page.note("update err " + JSON.stringify(e)))
    }

    P { attrs: ({ "data-k": "view" }); text: clip.view }
    Pre { attrs: ({ "data-k": "log" }); text: page.lines.join("\n") }
}
