// The browser's half of Wui's Terminal (lib/wui/web/terminal.js) without a browser: its
// screen against the emulator of Tui, its hook on a made-up DOM, and the element with a Tui
// Screen on its device. In a real browser: tests/tui/test-wui-terminal.sh.
Sys.setenv("QOREJS_TTY", "buffer");
var Dom = require("./tui/fake-dom.js");

var failed = 0;
function is(got, want, what) {
    got = JSON.stringify(got); want = JSON.stringify(want);
    if (got === want) return;
    failed++;
    print("FAIL: " + what + "\n   got: " + got + "\n  want: " + want);
}
function later(ms) { return new Promise(function (done) { setTimeout(done, ms); }); }
function read(path) {
    var f = new QFile(__dirname + "/" + path);
    f.open(QIODevice.ReadOnly);
    var text = String(f.readAll());
    f.close();
    return text;
}
var kept = [];                      // or the collector takes them
function make(path) {
    var c = Qt.createComponent("file://" + __dirname + "/" + path);
    if (c.status === 3) { print(c.errorString()); exit(1); }
    kept.push(c.createObject(null));
    return kept[kept.length - 1];
}

// A window as far as the hook looks at it. `cell`: the size of one, the element has 40 x 10.
function Window() {
    var self = this;
    this.hooks = {};
    this.frames = [];
    this.document = new Dom.FakeDocument();
    var doc = this.document, listeners = doc.listeners;
    doc.removeEventListener = function (t, fn) { listeners[t].splice(listeners[t].indexOf(fn), 1); };
    doc.fire = function (t, e) { (listeners[t] || []).slice().forEach(function (fn) { fn(e); }); };
    this.Wui = { hook: function (name, def) { self.hooks[name] = def; } };
    this.navigator = { platform: "Linux" };
    this.getComputedStyle = function () { return { fontSize: "14px", fontFamily: "monospace", paddingLeft: "8px", paddingRight: "8px",
                                                   paddingTop: "8px", paddingBottom: "8px" }; };
    this.requestAnimationFrame = function (fn) { self.frames.push(fn); };
    this.ResizeObserver = function (fn) { self.resized = fn; this.observe = this.disconnect = function () {}; };
    this.selection = null;
    this.getSelection = function () { return self.selection; };
    new Function("window", read("../lib/wui/web/terminal.js"))(this);
}
Window.prototype.picture = function () { this.frames.splice(0).forEach(function (fn) { fn(); }); };

function Mounted(attrs) {
    var win = this.win = new Window(), sent = this.sent = [], h = this.hook = Object.create(win.hooks["qore.terminal"]);
    h.el = win.document.createElement("qore-terminal");
    for (var a in attrs || {}) h.el.setAttribute(a, attrs[a]);
    h.el.clientWidth = 40 * 8 + 16;
    h.el.clientHeight = 10 * 16 + 16;
    h.emit = function (name, data) { sent.push([name, data]); return true; };
    win.document.root.appendChild(h.el);
    Dom.Elem.prototype.getBoundingClientRect = function () {
        return this.className === "qore-probe" ? { width: 800, height: 16 } : { left: 8, top: 8, width: 8 * h.grid.cols, height: 16 * h.grid.rows };
    };
    h.mounted();
}
Mounted.prototype.take = function () { return this.sent.splice(0); };
// What was typed since the last time, as one text.
Mounted.prototype.typed = function () {
    var h = this.hook, sent = this.sent;
    return later(50).then(function () {
        return sent.splice(0).filter(function (m) { return m[0] === "_typed"; }).map(function (m) { return m[1]; }).join("");
    });
};
Mounted.prototype.key = function (key, held) {
    var e = Object.assign({ key: key }, held || {});
    return this.hook._input.fire("keydown", e);
};

var cases = {
    // --- the screen, against VtParser --------------------------------------------------------
    "the same picture as Tui's Terminal": function () {
        var vt = make("tui/fixtures/terminal-vt.qml").vt;
        var Grid = new Window().hooks["qore.terminal"].Grid;
        return later(80).then(function () {
            var streams = {
                "lines": "one\r\ntwo\nthree\r\n\r\n    five",
                "wrap": new Array(100).join("0123456789") + "\r\nnext\x1b[H\x1b[2;79Hab" + "c",
                "the last column waits": "\x1b[24;80HX\x1b[1;1Htop",
                "scrolling": new Array(40).join("line\n") + "end",
                "cursor": "\x1b[5;10Ha\x1b[2Ab\x1b[3Dc\x1b[Bd\x1b[4Ce\x1b[Ef\x1b[2Fg\x1b[20Gh\x1b[12di\x1b[999;999Hj",
                "erase": new Array(25).join(new Array(81).join("#")) + "\x1b[3;5H\x1b[K\x1b[4;5H\x1b[1K\x1b[5;5H\x1b[2K\x1b[6;5H\x1b[7X\x1b[20;10H\x1b[J\x1b[2;3H\x1b[1J",
                "erase with a color": "\x1b[44m\x1b[2J\x1b[31mred\x1b[0mplain\x1b[K",
                "colors": "\x1b[31;42ma\x1b[91;102mb\x1b[38;5;196mc\x1b[48;5;240md\x1b[38;2;1;2;3me\x1b[48:2::7:8:9mf\x1b[38:5:21mg\x1b[39;49mh\x1b[38;5;300mi\x1b[38;5;9mj",
                "attributes": "\x1b[1ma\x1b[2;3mb\x1b[4mc\x1b[7md\x1b[22me\x1b[23;24mf\x1b[27mg\x1b[4:3mh\x1b[4:0mi\x1b[0;1mj\x1b[mk",
                "wide": "日本語 Größe 👍|" + new Array(39).join("漢") + "x漢y",
                "combining": "e\u0301a\u200bb\ufe0fc|",
                "second screen": "below\r\n\x1b[?1049h\x1b[?25l\x1b[31mabove\x1b[?1049lgoes on",
                "strings": "a\x1b]0;a title\x07b\x1b]8;;http://x/\x1b\\c\x1bP1;2|dcs\x1b\\d\x1b(Be\x1b=f\x1b[5 qg\x1b[?1002h\x1b[?1006hh\x1b[>0qi",
                "broken off": "a\x1b]0;title\x1b[31mb\x1bP1\x1b7c\x1b]0;t\x18d\x1b\\e",
                "save": "\x1b[3;3H\x1b[32m\x1b7\x1b[10;10H\x1b[0mx\x1b8y\x1b[s\x1b[Hz\x1b[uw",
                "tabs": "a\tb\t\tc\x08\x08d\x1b[79G\te",
                "reset": "gone\x1b[31m\x1bcback"
            };
            for (var name in streams) {
                // At once, and cut everywhere.
                [streams[name].length, 1, 7].forEach(function (step) {
                    var g = new Grid(80, 24), s = streams[name];
                    vt.write("\x1bc" + s);
                    for (var i = 0; i < s.length; i += step) g.feed(s.slice(i, i + step));
                    var got = [], want = [];
                    for (var y = 0; y < 24; y++) {
                        got.push(g.text(y));
                        want.push(vt.rowText(y));
                        for (var x = 0; x < 80; x++) {
                            var c = vt.cellAt(x, y), l = g.lines[y].look[x], rgb = function (v) {
                                return v === null ? -1 : typeof v === "number" ? [0, 0xcd0000, 0x00cd00, 0xcdcd00, 0xee, 0xcd00cd, 0xcdcd, 0xe5e5e5,
                                    0x7f7f7f, 0xff0000, 0xff00, 0xffff00, 0x5c5cff, 0xff00ff, 0xffff, 0xffffff][v] : parseInt(v.slice(1), 16);
                            };
                            var a = [c.fg, c.bg, c.attrs].join(), b = [rgb(l.fg), rgb(l.bg), l.attrs].join();
                            if (a !== b) { is(b, a, name + ", look of " + x + "," + y + " step " + step); return; }
                        }
                    }
                    is(got, want, name + ", in steps of " + step);
                });
            }
        }).then(function () {
            // Which characters are wide: all of them, in lines of 20 with a mark behind.
            var g = new Grid(80, 24), wrong = [], text = "", list = [];
            var compare = function () {
                vt.write("\x1b[2J\x1b[H" + text);
                g.reset();
                g.feed(text);
                list.forEach(function (from, y) {
                    var a = vt.rowText(y), b = g.text(y), x = 0;
                    while (x < 80 && vt.cellAt(x, y).ch !== 124) x++;
                    if (a !== b || g.lines[y].ch[x] !== "|") wrong.push(from.toString(16));
                });
                text = ""; list = [];
            };
            var ranges = [[0xA0, 0x2FF], [0x1100, 0x115F], [0x1E00, 0x200A], [0x2010, 0x2029 - 2], [0x2070, 0x20CF],
                          [0x2100, 0x2FFF], [0x3030, 0x3098], [0x309B, 0x3163], [0x3165, 0xA4FF], [0xAC00, 0xD7A3], [0xE000, 0xFDFF],
                          [0xFE30, 0xFE6F], [0xFF01, 0xFF9F], [0xFFA1, 0xFFEF], [0x1F000, 0x1FAFF], [0x20000, 0x201FF]];
            ranges.forEach(function (r) {
                for (var cp = r[0]; cp <= r[1]; cp += 20) {
                    list.push(cp);
                    for (var i = cp; i < cp + 20 && i <= r[1]; i++) text += String.fromCodePoint(i);
                    text += "|\r\n";
                    if (list.length === 23) compare();
                }
            });
            compare();
            is(wrong, [], "the width of characters");
        });
    },
    "a size that changes": function () {
        var Grid = new Window().hooks["qore.terminal"].Grid, g = new Grid(10, 4);
        g.feed("1\n2\n3\n漢漢漢漢漢");
        g.resize(9, 2);
        is([g.text(0), g.text(1), g.y], ["3", "漢漢漢漢", 1], "smaller: the lines at the cursor stay, no half characters");
        g.feed("\x1b[H" + "123456789");
        g.resize(12, 3);
        is([g.text(0), g.text(2), g.lines[0].ch.length], ["123456789", "", 12], "larger");
    },
    "a sequence without an end": function () {
        var Grid = new Window().hooks["qore.terminal"].Grid, g = new Grid(20, 2), t = Date.now();
        g.feed("\x1b]0;");
        for (var i = 0; i < 200; i++) g.feed(new Array(2000).join("x"));
        is([g.text(0), g.rest.length < 5000], ["", true], "a title for ever");
        g.feed("\x07ok");
        for (i = 0; i < 200; i++) g.feed("\x1b]0;" + new Array(2000).join("x"));
        g.feed("\x1b[1mok\x1b[" + new Array(9000).join("1") + "mok");
        is([g.text(0), Date.now() - t < 2000], ["okokok", true], "titles that are broken off");
    },

    // --- the hook ------------------------------------------------------------------------------
    "size, output and what was shown": function () {
        var m = new Mounted({ "aria-label": "Log" }), h = m.hook, view = h._view;
        is(m.take(), [["_opened", { cols: 40, rows: 10 }]], "measured, open");
        is([h._input.getAttribute("aria-label"), h._input.getAttribute("autocapitalize")], ["Log", "off"], "the field");
        h.received("reset");
        h.received("out", "a<b>&\x1b[1;31mred\x1b[0m 漢!");
        is(view.text(), "", "nothing before the picture");
        m.win.picture();
        var row = view.childNodes.filter(function (n) { return n.className === "qore-row"; })[0];
        is(row.text(), "a<b>&red 漢!", "text stays text");
        is(row.childNodes.map(function (n) { return n.nodeType === 3 ? n.data : [n.className, n.style.color || "", n.style.fontWeight || "", n.text()]; }),
           ["a<b>&", ["", "var(--terminal-1,#cd0000)", "bold", "red"], " ", ["qore-w2", "", "", "漢"], "!", ["qore-cursor qore-blink", "", "", ""]],
           "one span per look, a wide character in a box, the cursor");
        is(h._cursor.style.left, "12ch", "where the cursor is");
        h.received("out", "\x1b[?25l");
        m.win.picture();
        is(h._cursor.parentNode, null, "hidden");

        var big = new Array(40 * 1024).join("x");
        h.received("out", big);
        is(m.take(), [], "nothing to say yet");
        h.received("out", big);
        is(m.take(), [["_shown", h._total]], "after 64 K");

        h.el.clientWidth = 30 * 8 + 16;
        m.win.resized();
        m.win.resized();
        is(m.take(), [["_resized", { cols: 30, rows: 10 }]], "another size, once");
        h.el.clientWidth = 0;
        m.win.resized();
        is(m.take(), [], "not shown: no size");
        h.resumed();
        is(m.take(), [["_opened", { cols: 30, rows: 10 }]], "after a drop everything again");
        h.destroyed();
        m.win.picture();
        is(h.el.listeners.keydown.length, 0, "no listener left");
    },
    "keys": function () {
        var m = new Mounted(), keys = [
            ["Enter"], ["Tab"], ["Tab", { shiftKey: true }], ["Backspace"], ["ArrowUp"], ["ArrowLeft", { ctrlKey: true }], ["Home"],
            ["F1"], ["F4", { shiftKey: true }], ["F5"], ["F12", { altKey: true }], ["Delete"], ["PageDown", { shiftKey: true }],
            ["c", { ctrlKey: true }], ["x", { altKey: true }], [" ", { ctrlKey: true }], ["Escape"]];
        var e = keys.map(function (k) { return m.key(k[0], k[1]).defaultPrevented; });
        is(e.every(Boolean), true, "taken from the browser");
        return m.typed().then(function (t) {
            is(t, "\r\t\x1b[Z\x7f\x1b[A\x1b[1;5D\x1b[H\x1bOP\x1b[1;2S\x1b[15~\x1b[24;3~\x1b[3~\x1b[6;2~\x03\x1bx\x00\x1b", "their bytes");
            var left = [["a"], ["ß"], ["v", { ctrlKey: true }], ["C", { ctrlKey: true, shiftKey: true }], ["r", { metaKey: true }], ["Shift"],
                        ["@", { ctrlKey: true, altKey: true }], ["Process", { keyCode: 229 }], ["ä", { altKey: true }]];
            is(left.map(function (k) { return m.key(k[0], k[1]).defaultPrevented; }).some(Boolean), false, "left to the browser");
            return m.typed();
        }).then(function (t) {
            is(t, "", "… and not sent");
            m.hook._input.value = "é👍";
            m.hook._input.fire("input");
            m.hook._input.fire("compositionstart");
            m.hook._input.value = "に";
            m.hook._input.fire("input");
            m.hook._input.value = "日";
            m.hook._input.fire("compositionend");
            is(m.hook._input.value, "", "the field is empty again");
            return m.typed();
        }).then(function (t) {
            is(t, "é👍日", "text, and a word when it is complete");
            var paste = { clipboardData: { getData: function () { return "one\r\ntwo\n\tthree\x1b[31m\x07\u009b1m"; } } };
            m.hook._input.fire("paste", paste);
            return m.typed();
        }).then(function (t) {
            is(t, "one\rtwo\r    three[31m1m", "pasted: no control characters");
        });
    },
    "much text at once": function () {
        var m = new Mounted(), text = "x" + new Array(20001).join("👍");
        m.hook._send(text);
        for (var i = 0; i < 100; i++) m.key("ArrowDown");
        return later(150).then(function () {
            var parts = m.take().filter(function (p) { return p[0] === "_typed"; });
            is(parts.length < 6, true, "few messages: " + parts.length);
            is(parts.every(function (p) { return p[1].length <= 16384 && !/[\ud800-\udbff]$/.test(p[1]); }), true, "no half characters");
            is(parts.map(function (p) { return p[1]; }).join("").length, text.length + 300, "complete");
        });
    },
    "out with Escape, Escape, Tab": function () {
        var m = new Mounted();
        m.key("Escape");
        is(m.key("Tab").defaultPrevented, true, "one Escape is the application's");
        m.key("Escape"); m.key("Escape"); m.key("a");
        is(m.key("Tab").defaultPrevented, true, "a key in between");
        m.key("Escape"); m.key("Escape"); m.key("Shift");
        is(m.key("Tab", { shiftKey: true }).defaultPrevented, false, "the browser moves the focus");
        is(m.key("Tab").defaultPrevented, true, "once");
        is(m.hook._input.getAttribute("aria-description"), "Press Escape twice, then Tab, to leave.", "said to a screen reader");
    },
    "the mouse": function () {
        var m = new Mounted(), h = m.hook, doc = m.win.document;
        function ev(col, row, more) { return Object.assign({ button: 0, clientX: 8 + col * 8 + 3, clientY: 8 + row * 16 + 3 }, more || {}); }
        var e = h.el.fire("mousedown", ev(2, 1));
        doc.fire("mouseup", ev(2, 1));
        is([e.defaultPrevented, doc.activeElement === h._input], [false, true], "not asked for: a click gives the focus");
        is(h.el.fire("wheel", { deltaY: 120, deltaMode: 0 }).defaultPrevented, false, "the page scrolls");
        return m.typed().then(function (t) {
            is(t, "", "nothing sent");
            h.received("out", "\x1b[?1002h\x1b[?1006h");
            is(h.el.fire("mousedown", ev(2, 1, { shiftKey: true })).defaultPrevented, false, "Shift selects");
            doc.fire("mouseup", ev(2, 1));
            is(h.el.fire("mousedown", ev(2, 1)).defaultPrevented, true, "asked for");
            doc.fire("mousemove", ev(2, 1));
            doc.fire("mousemove", ev(3, 1));
            doc.fire("mousemove", ev(99, 99, { ctrlKey: true }));
            doc.fire("mouseup", ev(4, 1));
            doc.fire("mousemove", ev(5, 1));
            return m.typed();
        }).then(function (t) {
            is(t, "\x1b[<0;3;2M\x1b[<32;4;2M\x1b[<48;40;10M\x1b[<0;5;2m", "down, moved by cells, up");
            h.el.fire("wheel", ev(0, 0, { deltaY: 40, deltaMode: 0 }));
            h.el.fire("wheel", ev(0, 0, { deltaY: 40, deltaMode: 0 }));
            h.el.fire("wheel", ev(0, 0, { deltaY: -3, deltaMode: 1 }));
            h.el.fire("wheel", ev(0, 0, { deltaY: 3, deltaMode: 1, ctrlKey: true }));
            return m.typed();
        }).then(function (t) { is(t, "\x1b[<65;1;1M\x1b[<64;1;1M", "the wheel"); });
    },
    "copy": function () {
        var m = new Mounted(), h = m.hook, copied = null;
        h.received("out", "one\ntwo");
        m.win.picture();
        m.win.selection = { isCollapsed: false, anchorNode: h._view.childNodes[1], toString: function () { return "one   \ntwo  "; } };
        is(m.key("c", { ctrlKey: true }).defaultPrevented, false, "Ctrl+C with a selection is the browser's");
        h.el.fire("copy", { clipboardData: { setData: function (t, s) { copied = s; } } });
        is(copied, "one\ntwo", "without the empty cells");
        m.win.selection = null;
        is(m.key("c", { ctrlKey: true }).defaultPrevented, true, "without one it is a key");
    },

    // --- the element -----------------------------------------------------------------------
    "a Tui screen on it": function () {
        var page = make("tui/fixtures/wui-terminal.qml"), b = page.browser();
        return later(60).then(function () {
            is([page.term.columns, page.term.rows], [0, 0], "no size yet");
            is(b.out(), "", "nothing drawn without a browser");
            b.up("_opened", { cols: 30, rows: 5 });
            return later(80);
        }).then(function () {
            is([page.term.columns, page.term.rows, page.tui.columns, page.tui.rows], [30, 5, 30, 5], "its size");
            var s = b.out();
            is([s.indexOf("<reset>\x1b[?1049h\x1b[?25l"), /\x1b\[\?1002h/.test(s), /clicked 0/.test(s)], [0, true, true], "all of it");
            b.up("_typed", "\r");
            return later(80);
        }).then(function () {
            var s = b.out();
            is([/1/.test(s), s.length < 60], [true, true], "a key, and only what changed: " + JSON.stringify(s));
            is(page.heard, "\r", "typed()");
            b.up("_resized", { cols: 40, rows: 6 });
            return later(80);
        }).then(function () {
            is([page.tui.columns, /clicked 1/.test(b.out())], [40, true], "another size");
            // The page was reloaded: the same size, nothing on the screen.
            b.up("_opened", { cols: 40, rows: 6 });
            return later(80);
        }).then(function () {
            var s = b.out();
            is([s.indexOf("<reset>\x1b[?1049h\x1b[?25l"), /\x1b\[\?1002h/.test(s), /clicked 1/.test(s)], [0, true, true], "a second start");
            [{}, null, { cols: -1, rows: 5 }, "x", { cols: "NaN", rows: 1 }].forEach(function (bad) { b.up("_opened", bad); });
            b.up("_typed", { a: 1 });
            b.up("_shown", "nan");
            b.up("_shown", -5);
            return later(80);
        }).then(function () {
            is([b.out(), page.heard], ["", "\r"], "nonsense changes nothing");
            page.drop();                    // the screen goes, another comes
            return later(80);
        }).then(function () {
            is(/\x1b\[\?1049l/.test(b.out()), true, "the first one cleans up");
            page.another();
            return later(120);
        }).then(function () {
            is(/clicked 0/.test(b.out()), true, "the next one gets its size and draws");
            b.leave();
            page.tui.clicks = 7;
            return later(80);
        }).then(function () {
            is(b.out(), "", "nobody there, nothing sent");
        });
    },
    "a stream": function () {
        var page = make("tui/fixtures/wui-terminal.qml"), b = page.browser(), log = page.log;
        var utf8 = new Uint8Array([0x47, 0x72, 0xc3, 0xb6, 0xc3, 0x9f, 0x65]);
        log.write("before\n");
        return later(60).then(function () {
            b.to(log, "_opened", { cols: 80, rows: 24 });
            return later(50);
        }).then(function () {
            is(b.out(), "<reset>before\n", "what was written before");
            log.write(utf8.buffer.slice(0, 3));
            return later(40);
        }).then(function () {
            is(b.out(), "Gr", "half a character waits");
            log.write(utf8.subarray(3));
            return later(40);
        }).then(function () {
            is(b.out(), "öße", "… for the other half");
            for (var i = 0; i < 3000; i++) log.write("line " + i + " " + "0123456789012345678901234567890\n");
            return later(80);
        }).then(function () {
            is(b.count < 12, true, "gathered: " + b.count + " messages");
            b.out();
            b.to(log, "_opened", { cols: 80, rows: 24 });
            return later(50);
        }).then(function () {
            var s = b.out();
            is([s.length <= 65536 + 7, s.length > 60000, /^<reset>line \d+ 0/.test(s), /line 2999 0.*\n$/.test(s)], [true, true, true, true], "the end again, from the start of a line");
            // A browser that shows nothing: 256 K go out, 1 M waits, then all is dropped.
            var k = new Array(1024).join("x") + "\n";
            for (var i = 0; i < 200; i++) log.write(k);
            return later(60).then(function () {
                for (var i = 0; i < 300; i++) log.write(k);
                return later(60);
            }).then(function () {
                for (var i = 0; i < 1500; i++) log.write(k);
                return later(60);
            });
        }).then(function () {
            var n = b.out().length;
            is(n > 190 * 1024 && n < 320 * 1024, true, "not all of it: " + n);
            log.write("END\n");
            b.to(log, "_shown", n + 70000);
            return later(60);
        }).then(function () {
            var s = b.out();
            is([s.indexOf("<reset>"), s.length < 70000, /END\n$/.test(s)], [0, true, true], "it caught up: anew, with the end");
        });
    },
    "a page for all browsers": function () {
        var page = make("tui/fixtures/wui-terminal.qml");
        page.broadcast = true;
        var b = page.browser();
        return later(60).then(function () {
            b.up("_opened", { cols: 30, rows: 5 });
            return later(60);
        }).then(function () { is([b.out(), page.tui.columns === 30], ["<refused>", false], "says no"); });
    }
};

// Without a timer qorejs would end between two cases, with 0.
setTimeout(function () { print("FAIL: too slow"); exit(1); }, 45000);
(function next(names) {
    var name = names.shift();
    if (argv[1]) { name = argv[1]; names = []; }
    if (!name) { print(failed ? failed + " failed" : "OK"); return exit(failed ? 1 : 0); }
    var before = failed;
    Promise.resolve().then(cases[name]).catch(function (e) { failed++; print("FAIL: " + e + "\n" + (e && e.stack)); }).then(function () {
        print((failed === before ? "ok   " : "     ") + name);
        argv[1] = "";
        next(names);
    });
})(Object.keys(cases));
