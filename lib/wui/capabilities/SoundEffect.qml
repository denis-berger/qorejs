// A short sound played by the browser: an <audio> under the names of Qt's SoundEffect
// (docs/wui/README.md, Capability elements).
//
// source    a URL relative to the page root. A string: a QML url would resolve against the .qml file
// loops     plays per play(); SoundEffect.Infinite (-2) until stop()
// playing   true while the browser plays it; stays false on a broadcast page
// play() / stop()  Promises, unlike Qt's void
//
// Browsers play sound only after some click on the page: the first one anywhere unlocks the element.
// Until then permission is "prompt" and play() fails with "needs-gesture".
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
