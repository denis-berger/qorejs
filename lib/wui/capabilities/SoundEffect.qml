// A short sound played by the browser (plans/020-wui.md §9.12a) — Qt's
// SoundEffect names (QtMultimedia), backed by an <audio> element.
//
//   SoundEffect { id: beep; source: "alarm.wav"; volume: 0.8 }
//   Timer { onTriggered: if (hot) beep.play() }   // outside a handler: every viewer
//
// source    a URL the browser fetches — relative to the page root (the Wui
//           shell has <base href="/">), e.g. a file under --web-root. A string,
//           not Qt's url: a QML url would resolve against the .qml file.
// volume    0.0 … 1.0                 muted     bool
// loops     plays per play(); SoundEffect.Infinite (-2) until stop()
// playing   readonly; true while the browser plays it (per connection — on a
//           broadcast page it stays false, being N browsers' fact)
// play() / stop() — Promises (§9.12a rule 3), unlike Qt's void.
//
// Browsers play sound only after some click on the page (sticky activation):
// the element unlocks itself on the first click anywhere (§9.12a rule 8),
// and until then permission reads "prompt" and play() fails with reason
// "needs-gesture". A hidden page keeps it available — an alarm is for a page
// nobody looks at.
//
// Broadcast: play()/stop() inside an event handler reach the viewer who sent
// the event; anywhere else every viewer (§9.12a rule 14). To stop an alarm
// for everyone from a button, call stop() via Qt.callLater (outside the
// handler).
Capability {
    id: snd
    hook: "qore.sound"

    enum Loop { Infinite = -2 }

    property string source
    property real volume: 1.0
    property bool muted: false
    property int loops: 1
    readonly property bool playing: _viewers > 0 && !_shared && _playing

    property bool _playing: false

    attrs: ({ "data-source": source || null, "data-volume": volume, "data-muted": muted,
              "data-loops": loops })

    function play() { return _call("play", []); }
    function stop() { return _call("stop", []); }

    on_Event: (e) => { if (e && e.name === "playing") _playing = !!e.data; }
}
