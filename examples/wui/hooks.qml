// Client hooks — the browser-side code a synced tree cannot express:
//
//   qorejs --serve-web examples/wui/hooks.qml --web-root examples/wui/web
//
// Three jobs, all in web/hooks.js (listed in Page.scripts below), each a
// different direction across the wire:
//
//  - "tail" keeps a growing log scrolled to the bottom — unless you scrolled
//    up to read. Server -> hook through the tree: the log's children change,
//    the hook's updated() runs. "Jump to latest" is an Element.push(): an
//    imperative nudge, server -> hook, with no state behind it.
//  - "chart" hands a <canvas> to drawing code. The samples travel as STATE
//    (a data- attribute the hook reads in updated()), so a reconnect or a
//    second viewer redraws the same chart. A click is hook -> server:
//    this.emit("picked", {...}) fires the `picked` signal declared below.
//  - "copy" puts the log on the clipboard — a browser-only capability. The
//    button push()es "copy"; the hook answers with emit("copied", {...}).
//    (Shown here as an app hook; Wui's own `Clipboard` element does it with
//    no client code — examples/wui/capabilities.qml.)
//
// A hook never writes a property: what comes back is a signal the document
// declared on that element (`signal picked(var point)`), and the server checks
// it like any event (plans/020-wui.md §9.8a, §9.9b rule 7).
//
// Reads /proc, so Linux only.
import QtQml
import Wui

Page {
    id: page
    title: "hooks"
    stylesheets: ["hooks.css"]
    scripts: ["hooks.js"]

    property var lines: []                   // [{ seq, text }] — the log, capped
    property int seq: 0
    property var samples: []                 // the last 60 one-minute load averages
    property var picked: null                // { index, value, at } — a chart click
    property string toast: ""

    function readText(path) {
        var f = new QFile(path);
        if (!f.open(QIODevice.ReadOnly)) return "";
        var s = String(f.readAll());         // readAll, never atEnd(), on /proc (quirk #14)
        f.close();
        return s;
    }
    function clock() { return new Date().toTimeString().slice(0, 8); }
    function memPct() {
        var m = {};
        readText("/proc/meminfo").split("\n").forEach(l => {
            var kv = l.split(":");
            if (kv.length === 2) m[kv[0]] = parseInt(kv[1]);
        });
        return m.MemTotal ? Math.round(100 * (1 - m.MemAvailable / m.MemTotal)) : 0;
    }

    Timer {
        interval: 700; running: true; repeat: true; triggeredOnStart: true
        onTriggered: {
            var la = readText("/proc/loadavg").split(" ");
            var load = parseFloat(la[0]) || 0;
            page.samples = page.samples.concat([load]).slice(-60);
            page.seq++;
            var line = { seq: page.seq,
                         text: page.clock() + "  load " + load.toFixed(2) + "  mem " + page.memPct()
                               + "%  tasks " + (la[3] || "?") };
            page.lines = page.lines.concat([line]).slice(-300);
        }
    }
    Timer { id: toastTimer; interval: 2500; onTriggered: page.toast = "" }

    Header {
        H1 { text: "Client hooks" }
        Small { text: "tail · chart · copy — see examples/wui/web/hooks.js" }
    }

    Section {
        classes: ["card"]
        H2 { text: "Load, last 60 samples" }
        Element {
            tag: "canvas"
            hook: "chart"
            attrs: ({ "width": 640, "height": 160,
                      "data-points": JSON.stringify(page.samples),
                      "data-mark": page.picked ? page.picked.index : -1 })
            signal picked(var point)
            onPicked: (point) => page.picked = point
        }
        P {
            classes: ["muted"]
            text: page.picked ? "picked sample " + page.picked.index + ": load " + page.picked.value.toFixed(2)
                              : "click the chart to pick a sample"
        }
    }

    Section {
        classes: ["card"]
        Div {
            classes: ["bar"]
            H2 { text: "Log" }
            Button { text: "Jump to latest"; onClicked: log.push("bottom") }
            Button { text: "Copy"; onClicked: log.push("copy") }
            Span { classes: ["toast"]; visible: page.toast !== ""; text: page.toast }
        }
        Ol {
            id: log
            classes: ["log"]
            hook: "tail"
            signal copied(var result)
            onCopied: (result) => {
                page.toast = result.ok ? "copied " + result.chars + " characters" : "copy failed: " + result.error;
                toastTimer.restart();
            }
            Repeater {
                model: page.lines
                keyField: "seq"
                delegate: Li { text: modelData.text }
            }
        }
    }
}
