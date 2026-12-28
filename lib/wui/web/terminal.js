// terminal.js — the browser half of Wui's `Terminal` (plans/035-tui-in-browser.md). Served
// at /_qore/mod/Wui/terminal.js, loaded with the first element that is one.
//
// A hook (docs/wui/README.md, Client hooks) in three parts: Grid is the screen as cells
// and knows no browser, `paint` turns its changed lines into elements, the rest makes
// bytes of keys, text and the mouse.
//
// It is made for what Tui sends and for a log or a serial line with colors. It is no
// emulator for programs that expect an xterm: a sequence it does not know is skipped, and
// nothing is ever answered, since an answer would arrive as typed text. Titles, links and
// the clipboard (OSC) are ignored: the output may come from a device nobody vouches for.
//
// ES5 plus Promise (the V4 language floor, docs/wui/spec.md §3.2); without a browser it runs
// in tests/test-wui-terminal.js.
(function (root) {
    "use strict";
    var Wui = root.Wui;
    if (!Wui || typeof Wui.hook !== "function") return;
    var doc = root.document;

    // ------------------------------------------------------------- characters --

    // Two cells wide: the table of lib/tui/render/unicode-width.cpp. The two have to agree,
    // or the rest of the line is shifted (tests/test-wui-terminal.js compares them).
    var WIDE = [
        0x1100, 0x115F, 0x231A, 0x231B, 0x2329, 0x232A, 0x23E9, 0x23EC, 0x23F0, 0x23F0,
        0x23F3, 0x23F3, 0x25FD, 0x25FE, 0x2614, 0x2615, 0x2630, 0x2637, 0x2648, 0x2653,
        0x267F, 0x267F, 0x268A, 0x268F, 0x2693, 0x2693, 0x26A1, 0x26A1, 0x26AA, 0x26AB,
        0x26BD, 0x26BE, 0x26C4, 0x26C5, 0x26CE, 0x26CE, 0x26D4, 0x26D4, 0x26EA, 0x26EA,
        0x26F2, 0x26F3, 0x26F5, 0x26F5, 0x26FA, 0x26FA, 0x26FD, 0x26FD, 0x2705, 0x2705,
        0x270A, 0x270B, 0x2728, 0x2728, 0x274C, 0x274C, 0x274E, 0x274E, 0x2753, 0x2755,
        0x2757, 0x2757, 0x2795, 0x2797, 0x27B0, 0x27B0, 0x27BF, 0x27BF, 0x2B1B, 0x2B1C,
        0x2B50, 0x2B50, 0x2B55, 0x2B55, 0x2E80, 0x3029, 0x302E, 0x303E, 0x3041, 0x3096,
        0x309B, 0x3163, 0x3165, 0xA4C6, 0xA960, 0xA97C, 0xAC00, 0xD7A3, 0xF900, 0xFAD9,
        0xFE10, 0xFE19, 0xFE30, 0xFE6B, 0xFF01, 0xFF60, 0xFFE0, 0xFFE6, 0x16FE0, 0x16FE3,
        0x16FF0, 0x1B2FB, 0x1D300, 0x1D376, 0x1F004, 0x1F004, 0x1F0CF, 0x1F0CF,
        0x1F18E, 0x1F18E, 0x1F191, 0x1F19A, 0x1F200, 0x1F320, 0x1F32D, 0x1F335,
        0x1F337, 0x1F37C, 0x1F37E, 0x1F393, 0x1F3A0, 0x1F3CA, 0x1F3CF, 0x1F3D3,
        0x1F3E0, 0x1F3F0, 0x1F3F4, 0x1F3F4, 0x1F3F8, 0x1F43E, 0x1F440, 0x1F440,
        0x1F442, 0x1F4FC, 0x1F4FF, 0x1F53D, 0x1F54B, 0x1F54E, 0x1F550, 0x1F567,
        0x1F57A, 0x1F57A, 0x1F595, 0x1F596, 0x1F5A4, 0x1F5A4, 0x1F5FB, 0x1F64F,
        0x1F680, 0x1F6C5, 0x1F6CC, 0x1F6CC, 0x1F6D0, 0x1F6D2, 0x1F6D5, 0x1F6DF,
        0x1F6EB, 0x1F6EC, 0x1F6F4, 0x1F6FC, 0x1F7E0, 0x1F7F0, 0x1F90C, 0x1F93A,
        0x1F93C, 0x1F945, 0x1F947, 0x1F9FF, 0x1FA70, 0x1FAF8, 0x20000, 0x323AF
    ];

    // Without a cell of their own: marks on a letter and format characters. A browser knows
    // them, V4 the most common ones.
    var ZERO;
    try { ZERO = new RegExp("^[\\p{Mn}\\p{Me}\\p{Cf}\\u1160-\\u11ff\\u3164\\ud7b0-\\ud7ff\\uffa0]$", "u"); }
    catch (e) { ZERO = /^[\u0300-\u036f\u0483-\u0489\u1160-\u11ff\u1ab0-\u1ace\u1dc0-\u1dff\u200b-\u200f\u202a-\u202e\u2060-\u2064\u20d0-\u20f0\u2cef-\u2cf1\u2d7f\u2de0-\u2dff\u3164\ud7b0-\ud7ff\ufb1e\ufe00-\ufe0f\ufe20-\ufe2f\ufeff\uffa0]$/; }

    function widthOf(cp, s) {
        if (cp < 0x7F) return 1;
        if (cp < 0xA0) return 0;                    // the C1 controls
        if (cp < 0x300) return 1;                   // the soft hyphen, too
        if (ZERO.test(s)) return 0;
        var lo = 0, hi = WIDE.length / 2 - 1;
        while (lo <= hi) {
            var mid = (lo + hi) >> 1;
            if (cp < WIDE[2 * mid]) hi = mid - 1;
            else if (cp > WIDE[2 * mid + 1]) lo = mid + 1;
            else return 2;
        }
        return 1;
    }

    // ------------------------------------------------------------------- grid --

    var BOLD = 1, DIM = 2, ITALIC = 4, UNDERLINE = 8, REVERSE = 16;

    // A look is one object, however many cells have it. A color is null (the element's
    // own), 0 to 15 (the 16 named ones) or "#rrggbb".
    var PLAIN = { fg: null, bg: null, attrs: 0 };
    var LOOKS = {}, LOOK_COUNT = 0;
    function look(fg, bg, attrs) {
        if (fg === null && bg === null && !attrs) return PLAIN;
        var key = fg + "/" + bg + "/" + attrs, l = LOOKS[key];
        if (l) return l;
        if (++LOOK_COUNT > 5000) { LOOKS = {}; LOOK_COUNT = 1; }     // a rainbow
        return (LOOKS[key] = { fg: fg, bg: bg, attrs: attrs });
    }

    function hex(r, g, b) {
        function two(v) { v = Math.min(255, v); return (v < 16 ? "0" : "") + v.toString(16); }
        return "#" + two(r) + two(g) + two(b);
    }
    // The 256 colors: 16 named, a cube of 6 x 6 x 6, 24 grays.
    function color256(n) {
        if (n < 16) return n;
        if (n > 231) { var v = 8 + (n - 232) * 10; return hex(v, v, v); }
        function level(i) { return i ? 55 + 40 * i : 0; }
        n -= 16;
        return hex(level(Math.floor(n / 36)), level(Math.floor(n / 6) % 6), level(n % 6));
    }

    function Row(cols, l) {
        this.ch = [];                   // one character per cell, "" for the second half of a wide one
        this.look = [];
        for (var i = 0; i < cols; i++) { this.ch.push(" "); this.look.push(l); }
    }

    function Grid(cols, rows) {
        this.cols = cols;
        this.rows = rows;
        this.reset();
    }

    Grid.prototype.reset = function () {
        this.lines = this._blank();
        this.main = null;               // the lines and the cursor beneath the second screen
        this.x = this.y = 0;
        this.wrap = false;              // the last column is taken: the next character goes below
        this.fg = this.bg = null;
        this.attrs = 0;
        this.saved = null;
        this.cursor = true;
        this.shape = 0;
        this.mouse = false;
        this.rest = "";                 // the start of a sequence whose end has not come
        this.skipping = null;           // what ends one that is too long to keep
        this.touched = [];
        this.all = true;
    };

    Grid.prototype._blank = function () {
        var lines = [];
        for (var i = 0; i < this.rows; i++) lines.push(new Row(this.cols, PLAIN));
        return lines;
    };

    // As VtParser does it: with fewer lines the ones at the top go, as far as the line of
    // the cursor needs it.
    Grid.prototype.resize = function (cols, rows) {
        if (cols === this.cols && rows === this.rows) return;
        function fit(lines, y) {
            var above = Math.max(0, Math.min(y - (rows - 1), lines.length));
            lines.splice(0, above);
            lines.length = Math.min(lines.length, rows);
            lines.forEach(function (row) {
                row.ch.length = row.look.length = Math.min(cols, row.ch.length);
                while (row.ch.length < cols) { row.ch.push(" "); row.look.push(PLAIN); }
                if (row.ch[cols - 1] !== "" && widthOf(row.ch[cols - 1].codePointAt(0), row.ch[cols - 1]) === 2)
                    row.ch[cols - 1] = " ";         // cut through the middle
            });
            while (lines.length < rows) lines.push(new Row(cols, PLAIN));
            return y - above;
        }
        if (this.main) this.main.y = fit(this.main.lines, this.main.y);
        this.y = fit(this.lines, this.y);
        this.cols = cols;
        this.rows = rows;
        this._to(this.x, this.y);
        this.all = true;
    };

    Grid.prototype._to = function (x, y) {
        this.x = Math.max(0, Math.min(this.cols - 1, x));
        this.y = Math.max(0, Math.min(this.rows - 1, y));
        this.wrap = false;
    };

    // Half of a wide character does not stay behind.
    Grid.prototype._set = function (x, y, ch, l) {
        var row = this.lines[y];
        if (row.ch[x] === "" && x > 0) row.ch[x - 1] = " ";
        if (row.ch[x + 1] === "") row.ch[x + 1] = " ";
        row.ch[x] = ch;
        row.look[x] = l;
        this.touched[y] = true;
    };

    Grid.prototype._erase = function (y, from, to) {
        var l = look(null, this.bg, 0);
        for (var x = Math.max(0, from); x <= to && x < this.cols; x++) this._set(x, y, " ", l);
    };

    Grid.prototype._newLine = function () {
        this.x = 0;
        this.wrap = false;
        if (this.y < this.rows - 1) { this.y++; return; }
        this._scroll(1);
    };

    Grid.prototype._scroll = function (n) {
        var l = look(null, this.bg, 0);
        for (n = Math.min(n, this.rows); n > 0; n--) {
            this.lines.shift();
            this.lines.push(new Row(this.cols, l));
        }
        this.all = true;
    };

    Grid.prototype._put = function (s) {
        var w = widthOf(s.codePointAt(0), s);
        if (!w) return;
        if (w > this.cols) { w = 1; s = "?"; }
        if (this.wrap || this.x + w > this.cols) this._newLine();
        var l = look(this.fg, this.bg, this.attrs);
        this._set(this.x, this.y, s, l);
        if (w === 2) this._set2(this.x + 1, this.y, l);
        this.x += w;
        this.wrap = this.x >= this.cols;
        if (this.wrap) this.x = this.cols - 1;
    };

    Grid.prototype._set2 = function (x, y, l) {
        var row = this.lines[y];
        if (row.ch[x + 1] === "") row.ch[x + 1] = " ";
        row.ch[x] = "";
        row.look[x] = l;
    };

    Grid.prototype._look = function (params) {
        var self = this;
        // "38:2::r:g:b" is one parameter with parts, "38;2;r;g;b" five.
        var p = params.split(";").map(function (t) { return t.split(":"); });
        function color(i) {             // -> how many further parameters it took
            var parts = p[i], colons = parts.length > 1, v, c;
            v = colons ? parts.slice(1) : p.slice(i + 1, i + 5).map(function (t) { return t[0]; });
            if (Number(v[0]) === 5) {
                c = v[1] ? Number(v[1]) : NaN;
                if (c <= 255) c = color256(c); else c = undefined;
            } else if (Number(v[0]) === 2) {
                if (colons && v.length > 4) v.splice(1, 1);         // a color space
                if (v.length > 3) c = hex(Number(v[1]), Number(v[2]), Number(v[3]));
            } else {
                return 0;
            }
            if (c !== undefined) self[Number(parts[0]) === 38 ? "fg" : "bg"] = c;
            return colons ? 0 : Number(v[0]) === 5 ? 2 : 4;
        }
        for (var i = 0; i < p.length; i++) {
            var n = Number(p[i][0]) || 0;
            if (n === 0) { this.fg = this.bg = null; this.attrs = 0; }
            else if (n === 1) this.attrs |= BOLD;
            else if (n === 2) this.attrs |= DIM;
            else if (n === 3) this.attrs |= ITALIC;
            else if (n === 4 && p[i][1] === "0") this.attrs &= ~UNDERLINE;
            else if (n === 4 || n === 9) this.attrs |= UNDERLINE;
            else if (n === 7) this.attrs |= REVERSE;
            else if (n === 22) this.attrs &= ~(BOLD | DIM);
            else if (n === 23) this.attrs &= ~ITALIC;
            else if (n === 24) this.attrs &= ~UNDERLINE;
            else if (n === 27) this.attrs &= ~REVERSE;
            else if (n >= 30 && n <= 37) this.fg = n - 30;
            else if (n === 39) this.fg = null;
            else if (n >= 40 && n <= 47) this.bg = n - 40;
            else if (n === 49) this.bg = null;
            else if (n >= 90 && n <= 97) this.fg = n - 82;
            else if (n >= 100 && n <= 107) this.bg = n - 92;
            else if (n === 38 || n === 48) i += color(i);
        }
    };

    Grid.prototype._mode = function (n, on) {
        if (n === 25) this.cursor = on;
        else if (n === 1002 || n === 1000 || n === 1003) this.mouse = on;
        else if (n === 1049 || n === 1047 || n === 47) {
            if (on === !!this.main) return;
            if (on) {
                this.main = { lines: this.lines, x: this.x, y: this.y, fg: this.fg, bg: this.bg, attrs: this.attrs };
                this.lines = this._blank();
                this._to(0, 0);
            } else {
                var m = this.main;
                this.main = null;
                this.lines = m.lines;
                if (n === 1049) { this.fg = m.fg; this.bg = m.bg; this.attrs = m.attrs; this._to(m.x, m.y); }
                else this._to(this.x, this.y);
            }
            this.all = true;
        }
    };

    Grid.prototype._csi = function (prefix, params, middle, final) {
        var self = this, x = this.x, y = this.y;
        var n = params.split(/[;:]/).map(function (t) { return Math.min(99999, Number(t) || 0); });
        var one = n[0] || 1;
        if (prefix || middle) {
            if (prefix === "?" && !middle && (final === "h" || final === "l"))
                n.forEach(function (m) { self._mode(m, final === "h"); });
            else if (!prefix && middle === " " && final === "q")
                this.shape = n[0];
            return;
        }
        switch (final) {
        case "A": this._to(x, y - one); break;
        case "B": this._to(x, y + one); break;
        case "C": this._to(x + one, y); break;
        case "D": this._to(x - one, y); break;
        case "E": this._to(0, y + one); break;
        case "F": this._to(0, y - one); break;
        case "G": this._to(one - 1, y); break;
        case "d": this._to(x, one - 1); break;
        case "H": case "f": this._to((n[1] || 1) - 1, one - 1); break;
        case "J":
            if (n[0] > 3) break;
            for (var r = 0; r < this.rows; r++) {
                if (n[0] > 1 || (n[0] ? r < y : r > y)) this._erase(r, 0, this.cols - 1);
                else if (r === y) this._erase(r, n[0] ? 0 : x, n[0] ? x : this.cols - 1);
            }
            this.wrap = false;
            break;
        case "K":
            if (n[0] > 2) break;
            this._erase(y, n[0] ? 0 : x, n[0] === 1 ? x : this.cols - 1);
            this.wrap = false;
            break;
        case "X": this._erase(y, x, x + one - 1); break;
        case "S": this._scroll(one); break;
        case "m": this._look(params); break;
        case "s": this._save(); break;
        case "u": this._restore(); break;
        }
    };

    Grid.prototype._save = function () {
        this.saved = { x: this.x, y: this.y, fg: this.fg, bg: this.bg, attrs: this.attrs };
    };
    Grid.prototype._restore = function () {
        var s = this.saved || { x: 0, y: 0, fg: null, bg: null, attrs: 0 };
        this.fg = s.fg; this.bg = s.bg; this.attrs = s.attrs;
        this._to(s.x, s.y);
    };

    // A whole sequence at the start of a text: CSI; a string (OSC, DCS, …) up to its end,
    // or to the sequence that breaks it off; a character set; one more character.
    var SEQUENCE = /^\x1b(?:\[([<=>?]?)([\d;:]*)([ -\/]*)([@-~])|[\]PX^_][^\x07\x18\x1a\x1b]*(?:\x07|\x1b\\|[\x18\x1a]|(?=\x1b[^\\]))|[ -\/]+[0-~]|([0-OQ-WYZ\\`-~]))/;
    // … and one that is not complete.
    var START = /^\x1b(?:\[[<=>?]?[\d;:]*[ -\/]*|[\]PX^_][^\x07\x18\x1a\x1b]*\x1b?|[ -\/]*)$/;
    var MAX_REST = 4096;

    Grid.prototype.feed = function (text) {
        var s = this.rest + text, i = 0;
        this.rest = "";
        if (this.skipping) i = this._skip(s, 0);
        while (i < s.length) {
            var c = s.charCodeAt(i);
            if (c === 0x1B) {
                var tail = s.substr(i, MAX_REST), m = SEQUENCE.exec(tail);
                if (!m) {
                    if (START.test(tail)) {
                        if (tail.length < MAX_REST) { this.rest = tail; return; }
                        this.skipping = s[i + 1] === "[" ? /[@-~\x18\x1a\x1b]/ : /[\x07\x18\x1a\x1b]/;
                        i = this._skip(s, i + 2);
                        continue;
                    }
                    i++;                // broken off: what follows counts
                    if (s[i] === "[") i++;
                    continue;
                }
                i += m[0].length;
                if (m[4]) this._csi(m[1], m[2], m[3], m[4]);
                else if (m[5] === "7") this._save();
                else if (m[5] === "8") this._restore();
                else if (m[5] === "E" || m[5] === "D") this._newLine();
                else if (m[5] === "c") this.reset();
                continue;
            }
            if (c < 0x20) {
                if (c === 0x0A || c === 0x0B || c === 0x0C) this._newLine();
                else if (c === 0x0D) { this.x = 0; this.wrap = false; }
                else if (c === 0x08) this._to(this.x - 1, this.y);
                else if (c === 0x09) this._to((Math.floor(this.x / 8) + 1) * 8, this.y);
                i++;
                continue;
            }
            if (c === 0x7F) { i++; continue; }
            if (c >= 0xD800 && c < 0xDC00) {
                if (i + 1 === s.length) { this.rest = s[i]; return; }
                this._put(s.substr(i, 2));
                i += 2;
                continue;
            }
            this._put(s[i]);
            i++;
        }
    };

    // A sequence longer than anything that is kept, an endless title: to its end, which
    // may come later.
    Grid.prototype._skip = function (s, i) {
        var end = s.slice(i).search(this.skipping);
        if (end < 0) return s.length;
        this.skipping = null;
        return i + end + (s.charCodeAt(i + end) === 0x1B ? 0 : 1);
    };

    // One line as text, for tests and for copying.
    Grid.prototype.text = function (y) {
        return this.lines[y].ch.join("").replace(/ +$/, "");
    };

    // ------------------------------------------------------------------ paint --

    function element(tag, cls) {
        var el = doc.createElement(tag);
        el.className = cls;
        return el;
    }

    // The colors of an app's CSS go through custom properties, --terminal-0 to --terminal-15.
    var NAMED = ["#000000", "#cd0000", "#00cd00", "#cdcd00", "#0000ee", "#cd00cd", "#00cdcd", "#e5e5e5",
                 "#7f7f7f", "#ff0000", "#00ff00", "#ffff00", "#5c5cff", "#ff00ff", "#00ffff", "#ffffff"];
    var OWN_FG = "var(--terminal-foreground)", OWN_BG = "var(--terminal-background)";
    function css(c, own) {
        return c === null ? own : typeof c === "number" ? "var(--terminal-" + c + "," + NAMED[c] + ")" : c;
    }

    function dress(el, l) {
        var fg = css(l.fg, OWN_FG), bg = css(l.bg, OWN_BG);
        if (l.attrs & REVERSE) { var t = fg; fg = bg; bg = t; }
        if (fg !== OWN_FG) el.style.color = fg;
        if (l.attrs & DIM) el.style.color = "color-mix(in srgb," + fg + " 60%," + bg + ")";
        if (bg !== OWN_BG) el.style.backgroundColor = bg;
        if (l.attrs & BOLD) el.style.fontWeight = "bold";
        if (l.attrs & ITALIC) el.style.fontStyle = "italic";
        if (l.attrs & UNDERLINE) el.style.textDecoration = "underline";
    }

    // Is a character as wide in this font as a letter? Often it comes from another font.
    function Fits(el) {
        this.known = {};
        this.unit = 0;
        try {
            this.pen = doc.createElement("canvas").getContext("2d");
            var s = root.getComputedStyle(el);
            this.pen.font = s.fontSize + " " + s.fontFamily;
            this.unit = this.pen.measureText("0").width;
        } catch (e) { this.unit = 0; }
    }
    Fits.prototype.test = function (ch) {
        if (!this.unit || ch.charCodeAt(0) < 0x7F) return true;
        var k = this.known[ch];
        if (k === undefined) k = this.known[ch] = Math.abs(this.pen.measureText(ch).width - this.unit) < 0.05;
        return k;
    };

    // A line: one <span> for neighbours that look the same, and one of a fixed width for
    // each character that is wide or comes from another font.
    function paintRow(el, row, fits) {
        while (el.firstChild) el.removeChild(el.firstChild);
        var end = row.ch.length;
        while (end > 1 && row.ch[end - 1] === " " && row.look[end - 1] === PLAIN) end--;
        for (var x = 0; x < end; ) {
            var l = row.look[x], text = "", from = x, own = "";
            while (x < end && row.look[x] === l) {
                var ch = row.ch[x], wide = row.ch[x + 1] === "";
                if (wide || !fits.test(ch)) {
                    if (x > from) break;
                    own = wide ? "qore-w2" : "qore-w1";
                    text = ch;
                    x += wide ? 2 : 1;
                    break;
                }
                text += ch;
                x++;
            }
            var node = doc.createTextNode(text);
            if (l === PLAIN && !own) { el.appendChild(node); continue; }
            var span = element("span", own);
            dress(span, l);
            span.appendChild(node);
            el.appendChild(span);
        }
    }

    // ------------------------------------------------------------------- keys --

    var LETTER = { ArrowUp: "A", ArrowDown: "B", ArrowRight: "C", ArrowLeft: "D", Home: "H", End: "F",
                   F1: "P", F2: "Q", F3: "R", F4: "S" };
    var NUMBER = { Insert: 2, Delete: 3, PageUp: 5, PageDown: 6, F5: 15, F6: 17, F7: 18, F8: 19, F9: 20,
                   F10: 21, F11: 23, F12: 24 };
    var SINGLE = { Enter: "\r", Backspace: "\x7f", Escape: "\x1b", Tab: "\t" };
    var MAC = /Mac|iP/.test((root.navigator && root.navigator.platform) || "");

    // What a terminal sends for a key, "" for one the browser has to handle: text, which
    // comes as an `input` event, and everything it keeps for itself.
    function bytesOf(e) {
        var key = e.key, held = 1 + (e.shiftKey ? 1 : 0) + (e.altKey ? 2 : 0) + (e.ctrlKey ? 4 : 0);
        if (e.metaKey || e.isComposing || e.keyCode === 229) return "";
        if (LETTER.hasOwnProperty(key))
            return held > 1 ? "\x1b[1;" + held + LETTER[key] : (/^F/.test(key) ? "\x1bO" : "\x1b[") + LETTER[key];
        if (NUMBER.hasOwnProperty(key))
            return "\x1b[" + NUMBER[key] + (held > 1 ? ";" + held : "") + "~";
        if (key === "Tab" && e.shiftKey) return "\x1b[Z";
        if (SINGLE.hasOwnProperty(key)) return (e.altKey ? "\x1b" : "") + SINGLE[key];
        // One character. With AltGr it is text, and so is what Option makes on a Mac.
        if (!key || key.length !== 1 || (e.getModifierState && e.getModifierState("AltGraph"))) return "";
        if (e.ctrlKey && e.altKey) return "";
        if (e.ctrlKey) {
            if (e.shiftKey || (key === "v" && !MAC)) return "";
            if (key === " ") return "\x00";
            return /^[a-z\[\\\]^_]$/i.test(key) ? String.fromCharCode(key.toUpperCase().charCodeAt(0) & 0x1F) : "";
        }
        return e.altKey && /^[!-~]$/.test(key) ? "\x1b" + key : "";
    }

    // Pasted text: its lines end with Enter, and no other control character gets through.
    // A tab would go to the next field.
    function pasted(text) {
        return String(text).replace(/\r\n?|\n/g, "\r").replace(/\t/g, "    ").replace(/[\x00-\x0c\x0e-\x1f\x7f-\x9f]/g, "");
    }

    // ------------------------------------------------------------------- hook --

    var SHOWN_EVERY = 64 * 1024;        // characters, until the server hears of them
    var SEND_MS = 20;                   // at most this often: a server takes 100 messages a second
    var CHUNK = 16 * 1024;
    var NOTCH = 60;                     // pixels, one step of the wheel

    function on(self, target, type, fn, options) {
        target.addEventListener(type, fn, options);
        self._off.push(function () { target.removeEventListener(type, fn, options); });
    }

    Wui.hook("qore.terminal", {
        Grid: Grid, bytesOf: bytesOf, pasted: pasted, widthOf: widthOf,         // for tests

        mounted: function () {
            var self = this, el = this.el;
            this._off = [];
            this._size = null;
            this._total = this._told = 0;
            this._out = "";
            this._escapes = 0;
            this._lines = [];
            this.grid = new Grid(80, 24);

            this._view = element("div", "qore-view");
            this._cursor = element("div", "qore-cursor");
            this._cursor.setAttribute("aria-hidden", "true");
            // A character to measure by, and the place where text is typed: a phone shows its
            // keyboard for it, an input method writes there, the browser pastes there.
            this._probe = element("div", "qore-probe");
            this._probe.setAttribute("aria-hidden", "true");
            this._probe.appendChild(doc.createTextNode(new Array(101).join("0")));
            this._input = element("textarea", "qore-input");
            [["autocapitalize", "off"], ["autocomplete", "off"], ["autocorrect", "off"], ["spellcheck", "false"],
             ["rows", "1"]].forEach(function (a) { self._input.setAttribute(a[0], a[1]); });
            this._view.appendChild(this._input);
            el.appendChild(this._view);
            el.appendChild(this._probe);
            this.updated();

            on(this, el, "keydown", function (e) { self._key(e); });
            on(this, this._input, "input", function () { if (!self._composing) self._take(); });
            on(this, this._input, "compositionstart", function () { self._compose(true); });
            on(this, this._input, "compositionend", function () { self._compose(false); self._take(); });
            on(this, this._input, "paste", function (e) {
                var data = e.clipboardData;
                if (!data) return;                  // it goes into the field, then
                e.preventDefault();
                self._send(pasted(data.getData("text/plain")));
            });
            on(this, el, "copy", function (e) { self._copy(e); });
            on(this, el, "focus", function () { if (!self._pressing) self._input.focus(); });
            on(this, el, "mousedown", function (e) { self._press(e); });
            on(this, el, "wheel", function (e) { self._wheel(e); }, { passive: false });
            on(this, el, "contextmenu", function (e) { if (self._reports(e)) e.preventDefault(); });
            if (doc.activeElement === el) this._input.focus();

            if (root.ResizeObserver) {
                // The probe, too: a font may come late, or the page change its size.
                this._watch = new root.ResizeObserver(function () { self._measure(); });
                this._watch.observe(el);
                this._watch.observe(this._probe);
            }
            this._measure();
        },
        // For a screen reader. What the document says wins.
        updated: function () {
            this._input.setAttribute("aria-label", this.el.getAttribute("aria-label") || "Terminal");
            this._input.setAttribute("aria-description", this.el.getAttribute("aria-description") ||
                                     "Press Escape twice, then Tab, to leave.");
        },
        destroyed: function () {
            this._off.forEach(function (f) { f(); });
            if (this._release) this._release();
            if (this._watch) this._watch.disconnect();
            this._gone = true;
        },
        // What was on its way when the connection broke is lost.
        resumed: function () { this._open(); },

        received: function (name, data) {
            if (name === "reset") {
                this.grid.reset();
                this._total = this._told = 0;
                this._schedule();
            } else if (name === "out") {
                this.grid.feed(data);
                this._total += data.length;
                if (this._total - this._told >= SHOWN_EVERY) {
                    this._told = this._total;
                    this.emit("_shown", this._total);
                }
                this._schedule();
            } else if (name === "refused") {
                this.grid.reset();
                this.grid.feed(data);
                this._schedule();
            }
        },

        // ---------------------------------------------------------- size --

        _measure: function () {
            var el = this.el, unit = this._probe.getBoundingClientRect(), s = root.getComputedStyle(el);
            if (!unit.width || !unit.height || !el.clientWidth) return;     // not shown
            function px(v) { return parseFloat(v) || 0; }
            var w = el.clientWidth - px(s.paddingLeft) - px(s.paddingRight);
            var h = el.clientHeight - px(s.paddingTop) - px(s.paddingBottom);
            var size = { cols: Math.max(1, Math.min(1000, Math.floor(w * 100 / unit.width + 0.01))),
                         rows: Math.max(1, Math.min(500, Math.floor(h / unit.height + 0.01))) };
            if (!this._fits || this._unit !== unit.width) {
                this._unit = unit.width;
                this._fits = new Fits(el);
                this.grid.all = true;
                this._schedule();
            }
            var had = this._size;
            if (had && had.cols === size.cols && had.rows === size.rows) return;
            this._size = size;
            this.grid.resize(size.cols, size.rows);
            this._schedule();
            if (!had) this._open();
            else this.emit("_resized", size);
        },
        _open: function () { if (this._size) this.emit("_opened", this._size); },

        // --------------------------------------------------------- paint --

        // Once per picture. In a hidden page none comes, and the lines wait.
        _schedule: function () {
            var self = this;
            if (this._scheduled) return;
            this._scheduled = true;
            var run = function () {
                self._scheduled = false;
                if (!self._gone) self._paint();
            };
            if (root.requestAnimationFrame) root.requestAnimationFrame(run);
            else setTimeout(run, 0);
        },
        _paint: function () {
            var g = this.grid, view = this._view, lines = this._lines, y;
            if (!this._fits) return;
            while (lines.length > g.rows) view.removeChild(lines.pop());
            while (lines.length < g.rows) {
                var row = element("div", "qore-row");
                lines.push(row);
                view.appendChild(row);
                g.touched[lines.length - 1] = true;
            }
            for (y = 0; y < g.rows; y++)
                if (g.all || g.touched[y]) paintRow(lines[y], g.lines[y], this._fits);
            g.all = false;
            g.touched = [];

            var c = this._cursor, at = lines[g.y];
            if (c.parentNode) c.parentNode.removeChild(c);
            if (g.cursor) {
                c.className = "qore-cursor" + (g.shape > 4 ? " qore-bar" : g.shape > 2 ? " qore-line" : "") +
                              (g.shape && g.shape % 2 === 0 ? "" : " qore-blink");
                c.style.left = g.x + "ch";
                at.appendChild(c);
            }
            // An input method opens its window there.
            this._input.style.left = g.x + "ch";
            this._input.style.top = (at.offsetTop || 0) + "px";
        },

        // ---------------------------------------------------------- keys --

        _key: function (e) {
            // The way out for who has no mouse: Tab belongs to the application.
            if (e.key === "Tab" && this._escapes >= 2) { this._escapes = 0; return; }
            if (!/^(Shift|Control|Alt|Meta)$/.test(e.key)) this._escapes = e.key === "Escape" ? this._escapes + 1 : 0;
            if (e.ctrlKey && !e.shiftKey && !e.altKey && e.key === "c" && this._selected()) return;     // copy
            var bytes = bytesOf(e);
            // The terminal itself has the focus after a selection.
            if (e.target !== this._input && (bytes || (e.key && e.key.length === 1 && !e.ctrlKey && !e.metaKey)))
                this._input.focus();
            if (!bytes) return;
            e.preventDefault();
            this._send(bytes);
        },
        _take: function () {
            var text = this._input.value;
            this._input.value = "";
            if (text) this._send(text.replace(/\r\n?|\n/g, "\r"));
        },
        _compose: function (is) {
            this._composing = is;
            this._input.className = "qore-input" + (is ? " qore-composing" : "");
        },
        _send: function (text) {
            this._out += text;
            if (!this._out || this._timer) return;
            var self = this, wait = SEND_MS - (Date.now() - (this._sentAt || 0));
            if (wait <= 0) { this._flush(); return; }
            this._timer = setTimeout(function () { self._timer = null; self._flush(); }, Math.min(wait, SEND_MS));
        },
        _flush: function () {
            if (!this._out || this._gone) return;
            var n = Math.min(CHUNK, this._out.length), last = this._out.charCodeAt(n - 1);
            if (n < this._out.length && last >= 0xD800 && last < 0xDC00) n--;        // half a character
            this.emit("_typed", this._out.slice(0, n));
            this._out = this._out.slice(n);
            this._sentAt = Date.now();
            this._send("");
        },

        _selected: function () {
            var s = root.getSelection && root.getSelection();
            return s && !s.isCollapsed && this._view.contains(s.anchorNode) ? String(s) : "";
        },
        _copy: function (e) {
            var text = this._selected();
            if (!text || !e.clipboardData) return;
            e.clipboardData.setData("text/plain", text.replace(/[ \u00a0]+(?=\n|$)/g, ""));
            e.preventDefault();
        },

        // --------------------------------------------------------- mouse --

        // The mouse is the application's when it asked for it; with Shift it selects, as in
        // every terminal.
        _reports: function (e) { return this.grid.mouse && !e.shiftKey; },
        _cell: function (e) {
            var r = this._view.getBoundingClientRect(), g = this.grid;
            function at(p, size, n) { return Math.max(1, Math.min(n, Math.floor(p * n / size) + 1)); }
            return at(e.clientX - r.left, r.width, g.cols) + ";" + at(e.clientY - r.top, r.height, g.rows);
        },
        _report: function (code, e, end) {
            this._send("\x1b[<" + (code + (e.altKey ? 8 : 0) + (e.ctrlKey ? 16 : 0)) + ";" + this._cell(e) + end);
        },
        _press: function (e) {
            var self = this;
            if (e.target === this._input) return;
            if (this._release) this._release();
            if (!this._reports(e)) {
                // After a click, not before a selection: the focus would take it away.
                this._pressing = true;
                this._follow(null, function () { if (!self._selected()) self._input.focus(); });
                return;
            }
            e.preventDefault();
            this._input.focus();
            if (e.button > 2) return;
            var button = e.button, cell = this._cell(e);
            this._report(button, e, "M");
            this._follow(function (m) {
                var now = self._cell(m);
                if (now !== cell) { cell = now; self._report(32 + button, m, "M"); }
            }, function (up) { self._report(button, up, "m"); });
        },
        // Until the button is up, wherever that is.
        _follow: function (move, up) {
            var self = this;
            var release = function (e) {
                if (move) doc.removeEventListener("mousemove", move);
                doc.removeEventListener("mouseup", release);
                self._pressing = false;
                self._release = null;
                if (e) up(e);
            };
            if (move) doc.addEventListener("mousemove", move);
            doc.addEventListener("mouseup", release);
            this._release = release;
        },
        _wheel: function (e) {
            if (!this._reports(e) || !e.deltaY || e.ctrlKey) return;     // the page scrolls, or zooms
            e.preventDefault();
            var by = e.deltaMode === 1 ? e.deltaY * NOTCH / 3 : e.deltaMode === 2 ? e.deltaY * NOTCH : e.deltaY;
            this._turned = (this._turned || 0) * by < 0 ? by : (this._turned || 0) + by;
            for (var n = 0; Math.abs(this._turned) >= NOTCH && n < 10; n++) {
                this._report(this._turned < 0 ? 64 : 65, e, "M");
                this._turned -= this._turned < 0 ? -NOTCH : NOTCH;
            }
            if (n === 10) this._turned = 0;
        }
    });
})(window);
