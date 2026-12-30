// What only the browser can do, as elements of the document:
//
//   qorejs --serve-web examples/wui/capabilities.qml --web-root examples/wui/web
//
// then http://127.0.0.1:4242/, or from a phone the https address (QOREJS_TLS_CERT and
// QOREJS_TLS_KEY; qorejs-ca makes a private CA). Over http from elsewhere every panel says
// "unavailable / insecure".
//
//  - Clipboard: "Copy (click-bound)" writes inside the click, in the browser (copyOnClick). That
//    works everywhere. "Copy via device" calls writeText() from onClicked, after a round trip:
//    Chrome allows it for about 5 s, Safari says "needs-gesture".
//  - Notification: "Allow" asks inside its click (requestOnClick). "Notify in 5 s" is for another
//    tab in front; a click on the notification brings this one back.
//  - SoundEffect: web/alarm.wav, silent until there was a click somewhere in the page.
//
// Try another tab ("hidden") and no network ("disconnected").
import QtQml
import Wui

Page {
    id: page
    title: "capabilities"
    stylesheets: ["capabilities.css"]

    property string text: "Hello from the device — copied at " + new Date().toTimeString().slice(0, 8)
    property string result: ""
    property string noteResult: ""
    property bool loop: false
    property string soundResult: ""
    function failed(e) { return "failed — " + e.reason + (e.error && e.error !== e.reason ? " (" + e.error + ")" : ""); }
    function notify(how) {
        note.show({ body: how + " at " + new Date().toTimeString().slice(0, 8) }).then(
            (v) => page.noteResult = how + ": shown",
            (e) => page.noteResult = how + ": " + page.failed(e));
    }
    function stateText(c) {
        return "permission " + c.permission + (c.reason ? " · " + c.reason : "")
               + " · " + (c.available ? "available" : "not available");
    }

    function show(how, r) {
        result = how + ": " + (r.ok ? "copied " + (r.chars || (r.value && r.value.chars) || 0) + " characters"
                                    : "failed — " + r.reason + (r.error && r.error !== r.reason ? " (" + r.error + ")" : ""));
    }

    Main {
        H1 { text: "Capability elements" }
        P {
            classes: ["hint"]
            text: "Browser APIs the device cannot have — clipboard, notifications, sound — as elements of the document."
        }

        Section {
            classes: ["panel"]
            H2 { text: "Clipboard" }
            P {
                classes: ["state", clip.available ? "ok" : "off"]
                text: page.stateText(clip)
            }
            Textarea {
                value: page.text
                onValueChanged: page.text = value
            }
            P {
                Button {
                    text: "Copy (click-bound)"
                    Clipboard {
                        id: clip
                        text: page.text
                        copyOnClick: true
                        onCopied: (r) => page.show("click-bound", r)
                    }
                }
                Button {
                    text: "Copy via device"
                    onClicked: clip.writeText(page.text).then(
                        (v) => page.show("via device", { ok: true, value: v }),
                        (e) => page.show("via device", e))
                }
            }
            P { classes: ["result"]; visible: page.result !== ""; text: page.result }
        }

        Section {
            classes: ["panel"]
            H2 { text: "Notification" }
            P { classes: ["state", note.available ? "ok" : "off"]; text: page.stateText(note) }
            P {
                Button {
                    text: "Allow"
                    Notification {
                        id: note
                        requestOnClick: true
                        title: "qorejs capabilities"
                        tag: "capabilities-demo"
                        onActivated: (n) => page.noteResult = "activated (tag " + n.tag + ")"
                    }
                }
                Button { text: "Notify now"; onClicked: page.notify("from a click") }
                Button { text: "Notify in 5 s"; onClicked: later.restart() }
            }
            Timer { id: later; interval: 5000; onTriggered: page.notify("from a Timer") }
            P { classes: ["result"]; visible: page.noteResult !== ""; text: page.noteResult }
        }

        Section {
            classes: ["panel"]
            H2 { text: "SoundEffect" }
            P {
                classes: ["state", snd.available ? "ok" : "off"]
                text: page.stateText(snd) + (snd.playing ? " · playing" : "")
            }
            SoundEffect { id: snd; source: "alarm.wav"; loops: page.loop ? SoundEffect.Infinite : 1 }
            P {
                Button {
                    text: "Play"
                    onClicked: snd.play().then((v) => page.soundResult = "",
                                               (e) => page.soundResult = "play: " + page.failed(e))
                }
                Button { text: "Stop"; onClicked: snd.stop() }
                Button { text: page.loop ? "Loop: on" : "Loop: off"; onClicked: page.loop = !page.loop }
            }
            P { classes: ["result"]; visible: page.soundResult !== ""; text: page.soundResult }
        }
    }
}
