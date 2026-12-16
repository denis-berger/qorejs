// Capability elements — browser-only Web APIs as document elements
// (plans/wui.md §9.12a):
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
// Lock the phone or switch tabs: the panel shows "hidden". Drop the network
// for a few seconds: "disconnected", then the browser re-reports on resume.
import QtQml
import Wui

Page {
    id: page
    title: "capabilities"
    stylesheets: ["capabilities.css"]

    property string text: "Hello from the device — copied at " + new Date().toTimeString().slice(0, 8)
    property string result: ""

    function show(how, r) {
        result = how + ": " + (r.ok ? "copied " + (r.chars || (r.value && r.value.chars) || 0) + " characters"
                                    : "failed — " + r.reason + (r.error && r.error !== r.reason ? " (" + r.error + ")" : ""));
    }

    Main {
        H1 { text: "Capability elements" }
        P {
            classes: ["hint"]
            text: "Browser APIs the device cannot have — the clipboard first — as elements of the document."
        }

        Section {
            classes: ["panel"]
            H2 { text: "Clipboard" }
            P {
                classes: ["state", clip.available ? "ok" : "off"]
                text: "permission " + clip.permission
                      + (clip.reason ? " · " + clip.reason : "")
                      + " · " + (clip.available ? "available" : "not available")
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
    }
}
