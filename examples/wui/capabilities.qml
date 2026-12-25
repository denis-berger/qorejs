// Capability elements — browser-only Web APIs as document elements
// (plans/020-wui.md §9.12a):
//
//   qorejs --serve-web examples/wui/capabilities.qml --web-root examples/wui/web
//
// then open http://127.0.0.1:4242/ (localhost counts as secure) — or, from a
// phone, the https address (QOREJS_TLS_CERT + QOREJS_TLS_KEY; qorejs-ca makes
// a private CA). Over plain http to a LAN address every panel reads
// "unavailable / insecure", and the host says why at the first page.
//
// One panel per element: its live permission / reason / available, and every
// action in both forms:
//
//  - "Copy (click-bound)" holds a `Clipboard { copyOnClick: true }`: the
//    write runs INSIDE the browser's click handler, with the text already in
//    the browser. This is the form that works everywhere.
//  - "Copy via device" calls `writeText()` from the device's onClicked: a
//    round trip (click up, push down, write). Browsers want the write inside
//    a fresh click; Chrome keeps a click "fresh" for ~5 s, so on a LAN it
//    usually works — on a slow link or Safari it fails with reason
//    "needs-gesture". That difference is why both forms exist.
//
//  - Notification: "Allow" asks for permission inside its own click
//    (requestOnClick); "Notify now" calls show() from a click, "Notify in
//    5 s" from a Timer — switch to another tab meanwhile: a notification is
//    for a page nobody looks at, so it stays available while hidden. Click
//    the notification: `activated` comes back and the tab comes forward.
//  - SoundEffect: web/alarm.wav. Silent until the page saw a click (browser
//    autoplay rules); the first click anywhere unlocks it.
//
// Lock the phone or switch tabs: the clipboard panel shows "hidden". Drop the
// network for a few seconds: "disconnected", then the browser re-reports on
// resume.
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
