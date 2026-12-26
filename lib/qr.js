// QR Code encoder (model 2), pure JS — no dependency, V4-safe (no async/await,
// no object spread). Byte mode, one segment, versions 1-40, all four error
// correction levels; the mask is chosen by the standard penalty rules.
// Self-contained on purpose: a host prints the address of its page as a QR
// code on a serial console, where a phone camera is the only way to "type".
//
//   var qr = require("qorejs/qr");                  // hosts: require(':/qorejs/qr.js')
//   var code = qr.encode("http://cm4.local:4242/"); // throws RangeError when too long
//   code.size                   // modules per side (21 … 177)
//   code.version, code.level    // e.g. 2, "M"
//   code.dark(x, y)             // true = ink; 0-based, origin top-left
//   qr.render(code)             // Unicode half blocks, for a terminal
//   qr.toSvg(code, scale)       // one <path>, 1 unit per module
//
// ISO/IEC 18004. Structure after Nayuki's QR Code generator (MIT).

// --- error correction level ---------------------------------------------------
// The 2 format bits, and the row of each table below, for a level's name.
var LEVEL_ROW = { L: 1, M: 0, Q: 3, H: 2 };

// ECC codewords per block, [row][version - 1].
var ECC_PER_BLOCK = [
    [10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26,
     26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28],
    [7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28,
     28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30],
    [17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28,
     30, 24, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30],
    [13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30,
     28, 30, 30, 30, 30, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30],
];

// Number of blocks, [row][version - 1].
var NUM_BLOCKS = [
    [1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16,
     17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49],
    [1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8,
     8, 9, 9, 10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25],
    [1, 1, 2, 4, 4, 4, 5, 6, 8, 8, 11, 11, 16, 16, 18, 16, 19, 21, 25, 25,
     25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81],
    [1, 1, 2, 2, 4, 4, 6, 6, 8, 8, 8, 10, 12, 16, 12, 17, 16, 18, 21, 20,
     23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68],
];

// --- GF(256), the QR polynomial 0x11D -----------------------------------------
var EXP = new Array(512), LOG = new Array(256);
(function () {
    var x = 1;
    for (var i = 0; i < 255; i++) {
        EXP[i] = x;
        LOG[x] = i;
        x <<= 1;
        if (x & 0x100) x ^= 0x11D;
    }
    for (i = 255; i < 512; i++) EXP[i] = EXP[i - 255];
})();

function gfMul(a, b) { return a && b ? EXP[LOG[a] + LOG[b]] : 0; }

// --- bit buffer ---------------------------------------------------------------
function BitBuffer() { this.bits = []; }
BitBuffer.prototype.append = function (value, length) {
    for (var i = length - 1; i >= 0; i--) this.bits.push((value >>> i) & 1);
};
BitBuffer.prototype.length = function () { return this.bits.length; };

// --- UTF-8 --------------------------------------------------------------------
function utf8(text) {
    var out = [];
    for (var i = 0; i < text.length; i++) {
        var c = text.charCodeAt(i);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.length) {
            var d = text.charCodeAt(i + 1);
            if (d >= 0xDC00 && d <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i++; }
        }
        if (c >= 0xD800 && c <= 0xDFFF) c = 0xFFFD;    // half of a pair
        if (c < 0x80) out.push(c);
        else if (c < 0x800) out.push(0xC0 | (c >> 6), 0x80 | (c & 63));
        else if (c < 0x10000) out.push(0xE0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
        else out.push(0xF0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
    }
    return out;
}

// --- sizes --------------------------------------------------------------------
// Modules that carry codewords in `version`, less the ECC: where the data goes.
function dataCapacityBytes(version, row) {
    var result = (16 * version + 128) * version + 64;    // finders + format + timing
    if (version >= 2) {
        var numAlign = Math.floor(version / 7) + 2;
        result -= (25 * numAlign - 10) * numAlign - 55;
        if (version >= 7) result -= 36;
    }
    return Math.floor(result / 8) - ECC_PER_BLOCK[row][version - 1] * NUM_BLOCKS[row][version - 1];
}

// The smallest version whose data area holds `bytes` codewords (the 4-bit
// mode and the 8/16-bit count are added here), or 0.
function fitVersion(bytes, row) {
    for (var v = 1; v <= 40; v++) {
        var countBits = v <= 9 ? 8 : 16;
        if (Math.ceil((4 + countBits + bytes.length * 8) / 8) <= dataCapacityBytes(v, row)) return v;
    }
    return 0;
}

// Centre coordinates of the alignment patterns along one axis.
function alignPositions(version) {
    if (version === 1) return [];
    var numAlign = Math.floor(version / 7) + 2;
    var size = version * 4 + 17;
    var step = version === 32 ? 26
             : Math.ceil((version * 4 + 4) / (numAlign * 2 - 2)) * 2;
    // Walked down from the far end; the near end is always 6.
    var pos = [6];
    for (var i = 1; i < numAlign; i++) pos.push(size - 7 - (numAlign - 1 - i) * step);
    return pos;
}

// --- Reed-Solomon: the `degree` ECC codewords of `data` ------------------------
function rsEcc(data, degree) {
    // The generator polynomial (x + a^0)(x + a^1)…, coefficients high to low,
    // monic: grown one root at a time, each step multiplying by (x + a^i).
    var gen = [1];
    for (var i = 0; i < degree; i++) {
        var next = new Array(gen.length + 1);
        for (var j = 0; j < gen.length; j++) {
            next[j] ^= gen[j];                      // x * gen
            next[j + 1] ^= gfMul(gen[j], EXP[i]);   // a^i * gen
        }
        gen = next;
    }
    var rem = new Array(data.length + degree);  // data, then `degree` zeroes
    for (i = 0; i < rem.length; i++) rem[i] = i < data.length ? data[i] : 0;
    for (i = 0; i < data.length; i++) {
        var factor = rem[i];
        for (j = 1; j < gen.length; j++) rem[i + j] ^= gfMul(gen[j], factor);
    }
    return rem.slice(data.length);
}

// --- the code -----------------------------------------------------------------
// Modules, a row per line: 1 dark, 0 light. `fn` marks function patterns and
// reserved areas, which the mask never touches.
function Grid(size) {
    this.size = size;
    this.m = [];
    this.fn = [];
    for (var y = 0; y < size; y++) {
        this.m.push(new Array(size).fill(0));
        this.fn.push(new Array(size).fill(false));
    }
}
Grid.prototype.set = function (x, y, dark) {
    this.m[y][x] = dark ? 1 : 0;
    this.fn[y][x] = true;
};

function drawFunction(grid, version) {
    var size = grid.size;
    function finder(x, y) {
        for (var dy = -4; dy <= 4; dy++)
            for (var dx = -4; dx <= 4; dx++) {
                var px = x + dx, py = y + dy;
                if (px < 0 || px >= size || py < 0 || py >= size) continue;
                var d = Math.max(Math.abs(dx), Math.abs(dy));
                grid.set(px, py, d !== 2 && d !== 4);
            }
    }
    // Timing first: it runs through the finder patterns' edge row and column,
    // which the finders then draw solid over it.
    for (var k = 0; k < size; k++) {            // timing
        grid.set(6, k, k % 2 === 0);
        grid.set(k, 6, k % 2 === 0);
    }

    finder(3, 3);
    finder(size - 4, 3);
    finder(3, size - 4);

    var pos = alignPositions(version), last = pos.length - 1;
    for (var i = 0; i < pos.length; i++)
        for (var j = 0; j < pos.length; j++) {
            if ((i === 0 && j === 0) || (i === 0 && j === last) || (i === last && j === 0))
                continue;                       // under a finder
            for (var dy = -2; dy <= 2; dy++)
                for (var dx = -2; dx <= 2; dx++)
                    grid.set(pos[i] + dx, pos[j] + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1);
        }

    // Reserve the format and version information; real values come last.
    for (k = 0; k <= 5; k++) { grid.set(k, 8, false); grid.set(8, k, false); }   // not 6: timing
    grid.set(7, 8, false); grid.set(8, 7, false); grid.set(8, 8, false);
    for (k = 0; k < 8; k++) grid.set(size - 1 - k, 8, false);
    for (k = 0; k < 7; k++) grid.set(8, size - 7 + k, false);
    grid.set(8, size - 8, true);                // the dark module
    if (version >= 7)
        for (k = 0; k < 18; k++) {
            grid.set(Math.floor(k / 3), size - 11 + k % 3, false);
            grid.set(size - 11 + k % 3, Math.floor(k / 3), false);
        }
}

// Format information: 2 level bits + 3 mask bits, BCH(15,5), XOR 0x5412.
function drawFormat(grid, row, mask) {
    var data = (row << 3) | mask, rem = data;
    for (var i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
    var bits = ((data << 10) | rem) ^ 0x5412;
    var size = grid.size;
    function bit(i) { return ((bits >>> i) & 1) === 1; }
    // Around the top-left finder …
    for (i = 0; i <= 5; i++) grid.set(8, i, bit(i));
    grid.set(8, 7, bit(6));
    grid.set(8, 8, bit(7));
    grid.set(7, 8, bit(8));
    for (i = 9; i < 15; i++) grid.set(14 - i, 8, bit(i));
    // … and split under the top-right and beside the bottom-left one.
    for (i = 0; i < 8; i++) grid.set(size - 1 - i, 8, bit(i));
    for (i = 8; i < 15; i++) grid.set(8, size - 15 + i, bit(i));
    grid.set(8, size - 8, true);
}

// Version information (version 7 and up): 6 bits, BCH(18,6), XOR 0x1F25.
function drawVersion(grid, version) {
    var rem = version;
    for (var i = 0; i < 12; i++) rem = (rem << 1) ^ ((rem >>> 11) * 0x1F25);
    var bits = (version << 12) | rem, size = grid.size;
    for (i = 0; i < 18; i++) {
        var b = ((bits >>> i) & 1) === 1;
        grid.set(size - 11 + i % 3, Math.floor(i / 3), b);
        grid.set(Math.floor(i / 3), size - 11 + i % 3, b);
    }
}

var MASKS = [
    function (x, y) { return (x + y) % 2 === 0; },
    function (x, y) { return y % 2 === 0; },
    function (x, y) { return x % 3 === 0; },
    function (x, y) { return (x + y) % 3 === 0; },
    function (x, y) { return (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0; },
    function (x, y) { return (x * y) % 2 + (x * y) % 3 === 0; },
    function (x, y) { return ((x * y) % 2 + (x * y) % 3) % 2 === 0; },
    function (x, y) { return ((x + y) % 2 + (x * y) % 3) % 2 === 0; }
];

// The penalty score of a finished code (ISO 18004 §8.8.2); the lowest wins.
function penalty(g) {
    var size = g.size, m = g.m, score = 0, x, y, run, color, i;
    // 3 points per run of 5+ like modules, 40 per finder-like pattern, in
    // every row and column.
    function line(get) {
        for (var start = 0; start < size; start++) {
            if (start === 0 || get(start - 1) !== get(start)) run = 1;
            else if (++run === 5) score += 3;
            else if (run > 5) score++;
            // 1:1:3:1:1 with a 4-module light margin on either side.
            if (start + 7 <= size &&
                get(start) === 1 && get(start + 1) === 0 && get(start + 2) === 1 &&
                get(start + 3) === 1 && get(start + 4) === 1 && get(start + 5) === 0 &&
                get(start + 6) === 1) {
                var before = start >= 4 && !get(start - 1) && !get(start - 2) && !get(start - 3) && !get(start - 4);
                var after = start + 11 <= size && !get(start + 7) && !get(start + 8) && !get(start + 9) && !get(start + 10);
                if (before || after) score += 40;
            }
        }
    }
    for (y = 0; y < size; y++) line((function (yy) { return function (xx) { return m[yy][xx]; }; })(y));
    for (x = 0; x < size; x++) line((function (xx) { return function (yy) { return m[yy][xx]; }; })(x));
    // 3 points per 2x2 block of one color.
    for (y = 0; y < size - 1; y++)
        for (x = 0; x < size - 1; x++) {
            color = m[y][x];
            if (color === m[y][x + 1] && color === m[y + 1][x] && color === m[y + 1][x + 1]) score += 3;
        }
    // 10 points per 5% of dark modules away from 50%.
    var dark = 0;
    for (y = 0; y < size; y++) for (x = 0; x < size; x++) dark += m[y][x];
    var total = size * size;
    score += (Math.ceil(Math.abs(dark * 20 - total * 10) / total) - 1) * 10;
    return score;
}

// `mask` (0-7) picks the mask instead of scoring all eight.
function encode(text, level, mask) {
    var name = String(level || "M").toUpperCase();
    if (!{}.hasOwnProperty.call(LEVEL_ROW, name))
        throw new RangeError("QR Code: unknown error correction level " + name + " (L, M, Q, H)");
    var row = LEVEL_ROW[name];
    var fixed = mask === undefined ? undefined : Number(mask);
    if (fixed !== undefined && !(fixed >= 0 && fixed <= 7 && Math.floor(fixed) === fixed))
        throw new RangeError("QR Code: mask must be 0-7, got " + mask);
    var bytes = utf8(String(text));
    var version = fitVersion(bytes, row);
    if (!version) {
        // The mode and count bits round up to 2 codewords (versions 1-9) or 3.
        var most = dataCapacityBytes(40, row) - 3;
        throw new RangeError("QR Code: " + bytes.length + " bytes do not fit at level " + name +
                             " (at most " + most + ")");
    }

    // The bit stream: byte mode, the count, the data; then the terminator and
    // the pad codewords up to the data capacity.
    var bits = new BitBuffer();
    bits.append(4, 4);
    bits.append(bytes.length, version <= 9 ? 8 : 16);
    for (var i = 0; i < bytes.length; i++) bits.append(bytes[i], 8);
    var capacity = dataCapacityBytes(version, row) * 8;
    bits.append(0, Math.min(4, capacity - bits.length()));
    bits.append(0, (8 - bits.length() % 8) % 8);
    for (var pad = 0xEC; bits.length() < capacity; pad ^= 0xEC ^ 0x11) bits.append(pad, 8);
    var data = [];
    for (i = 0; i < bits.length(); i += 8) {
        var b = 0;
        for (var j = 0; j < 8; j++) b = (b << 1) | bits.bits[i + j];
        data.push(b);
    }

    // Data into blocks (some one codeword longer), ECC per block, interleaved.
    var eccLen = ECC_PER_BLOCK[row][version - 1];
    var numBlocks = NUM_BLOCKS[row][version - 1];
    var raw = dataCapacityBytes(version, row) + eccLen * numBlocks;
    var numShort = numBlocks - raw % numBlocks;
    var shortLen = Math.floor(raw / numBlocks);
    var blocks = [], at = 0;
    for (i = 0; i < numBlocks; i++) {
        var dat = data.slice(at, at + shortLen - eccLen + (i < numShort ? 0 : 1));
        at += dat.length;
        var ecc = rsEcc(dat, eccLen);
        if (i < numShort) dat.push(0);         // a placeholder, skipped below
        blocks.push(dat.concat(ecc));
    }
    var all = [];
    for (i = 0; i < blocks[0].length; i++)
        for (var j2 = 0; j2 < numBlocks; j2++)
            if (i !== shortLen - eccLen || j2 >= numShort) all.push(blocks[j2][i]);

    var size = version * 4 + 17;
    var grid = new Grid(size);
    drawFunction(grid, version);
    if (version >= 7) drawVersion(grid, version);
    // Every mask, scored; the format information names the winner.
    var best = null, bestScore = Infinity, bestMask = 0;
    for (var mask = fixed === undefined ? 0 : fixed; mask <= (fixed === undefined ? 7 : fixed); mask++) {
        var g = new Grid(size), k = 0, upward, x, y;
        for (y = 0; y < size; y++) {
            g.fn[y] = grid.fn[y].slice();
            g.m[y] = grid.m[y].slice();
        }
        for (var right = size - 1; right >= 1; right -= 2) {
            if (right === 6) right = 5;        // skip the timing column
            for (var vert = 0; vert < size; vert++)
                for (var c = 0; c < 2; c++) {
                    x = right - c;
                    upward = ((right + 1) & 2) === 0;
                    y = upward ? size - 1 - vert : vert;
                    if (g.fn[y][x]) continue;
                    var bit = k < all.length * 8 ? ((all[k >>> 3] >>> (7 - (k & 7))) & 1) : 0;
                    k++;
                    g.m[y][x] = MASKS[mask](x, y) ? bit ^ 1 : bit;
                }
        }
        drawFormat(g, row, mask);
        var s = penalty(g);
        if (s < bestScore) { bestScore = s; best = g; bestMask = mask; }
    }

    var m = best.m;
    return {
        size: size, version: version, level: name, mask: bestMask,
        dark: function (x, y) { return m[y][x] === 1; }
    };
}

// Unicode half blocks: one character is one module wide and two modules
// TALL, which keeps the code square on a terminal's tall cells.
// `quiet` light modules frame it (the standard asks 4). A reader wants dark modules on
// light ones: as it is for a terminal that writes dark on light, `inverse` for one
// that writes light on dark. There the light modules are drawn, the frame too.
function render(code, options) {
    var o = options || {};
    var quiet = o.quiet === undefined ? 4 : o.quiet;
    // Indexed by [top dark | bottom dark << 1].
    var ink = o.inverse ? ["█", "▄", "▀", " "] : [" ", "▀", "▄", "█"];
    var total = code.size + quiet * 2;
    var at = function (x, y) {
        return x >= quiet && y >= quiet && x < quiet + code.size && y < quiet + code.size
            ? (code.dark(x - quiet, y - quiet) ? 1 : 0) : 0;
    };
    var lines = [];
    for (var y = 0; y < total; y += 2) {
        var line = "";
        for (var x = 0; x < total; x++) line += ink[at(x, y) | (at(x, y + 1) << 1)];
        lines.push(line);
    }
    return lines.join("\n");
}

// A single square `<path>` (one subpath per dark module) — for a page, a
// print-out, a label.
function toSvg(code, scale) {
    var s = scale || 4, quiet = 4, total = (code.size + quiet * 2) * s, d = "";
    for (var y = 0; y < code.size; y++)
        for (var x = 0; x < code.size; x++)
            if (code.dark(x, y))
                d += "M" + (x + quiet) * s + " " + (y + quiet) * s + "h" + s + "v" + s + "h-" + s + "z";
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ' + total + " " + total + '">' +
           '<rect width="100%" height="100%" fill="#fff"/><path d="' + d + '" fill="#000"/></svg>';
}

module.exports = { encode: encode, render: render, toSvg: toSvg };
