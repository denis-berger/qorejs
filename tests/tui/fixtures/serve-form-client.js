#!/usr/bin/env qorejs
// requires: httpserver
// A client that fills in examples/tui/remote-form.qml, on the port argv[1]:
//
//   1. the form                    -> DEVICE SETTINGS
//   2. Ctrl-E Ctrl-U               -> "editing: :4242"      (it starts filled in)
//   3. "nas dev"                   -> "editing: nas dev:4242"
//   4. Ctrl-W                      -> "editing: nas :4242"
//   5. Tab x4 to Save, Enter       -> "saved: nas :4242"
//   6. Esc                         -> the host closes
//
// Only what changes is drawn, so a text need not come in one piece. A RESIZE frame (0x02) after
// each step has all of it drawn. The output is kept from the start, so each text must be one that
// comes only once.

var { WebSocket } = require('qore:httpserver');

var port = parseInt(argv[1], 10);
if (!port) { print("usage: serve-form-client.js <port>"); exit(1); }

function frame(type, payload) {
    var n = payload.length;
    var out = new Uint8Array(5 + n);
    out[0] = type;
    out[1] = (n >> 24) & 255; out[2] = (n >> 16) & 255;
    out[3] = (n >> 8) & 255;  out[4] = n & 255;
    for (var i = 0; i < n; i++) out[5 + i] = payload.charCodeAt(i) & 255;
    return out.buffer;
}

var ws = new WebSocket();
var screen = "";            // rendered text, accumulated across frames
var step = -1;
var pending = null;         // scheduled repaint
var rows = 40;
var settled = false;

var steps = [
    { keys: "",             expect: "DEVICE SETTINGS"       },
    { keys: "\x05\x15",     expect: "editing: :4242"        },  // Ctrl-E, Ctrl-U
    { keys: "nas dev",      expect: "editing: nas dev:4242" },
    { keys: "\x17",         expect: "editing: nas :4242"    },  // Ctrl-W eats "dev"
    { keys: "\t\t\t\t\r",   expect: "saved: nas :4242"      },  // 4x Tab -> Save, Enter
];

function repaint() {
    rows = (rows === 40) ? 41 : 40;                // a real size change, or no re-emit
    ws.send(frame(0x02, JSON.stringify({ cols: 100, rows: rows })));
}

function advance() {
    // One pending repaint at a time: two resizes landing together coalesce into
    // a single render, and the second full frame never comes.
    if (pending) { clearTimeout(pending); pending = null; }
    step++;
    if (step >= steps.length) {
        print("FORM_OK");
        settled = true;
        ws.send(frame(0x01, "\x1b"));              // Esc -> the document's done()
        return;
    }
    if (steps[step].keys.length)
        ws.send(frame(0x01, steps[step].keys));
    // Let the device apply the keys, then force a full frame to assert against.
    pending = setTimeout(repaint, 250);
}

ws.connected.connect(function () {
    ws.send(frame(0x03, JSON.stringify({ cols: 100, rows: rows, tier: "truecolor" })));
    advance();
});

ws.binaryMessage.connect(function (buf) {
    if (settled || step < 0 || step >= steps.length) return;
    screen += String(buf).replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, "");
    if (screen.indexOf(steps[step].expect) >= 0) {
        print("STEP_OK " + steps[step].expect);
        advance();
    }
});

ws.closed.connect(function () {
    if (settled) { print("CLIENT_OK"); exit(0); }
    print("FAIL: closed at step " + step + " (" + steps[step].expect + ")");
    exit(1);
});

ws.open("ws://127.0.0.1:" + port + "/screen");

setTimeout(function () {
    print("FAIL: timed out at step " + step +
          (step < steps.length ? " waiting for '" + steps[step].expect + "'" : ""));
    print("       last frame tail: " + JSON.stringify(screen.slice(-200)));
    exit(1);
}, 8000);
