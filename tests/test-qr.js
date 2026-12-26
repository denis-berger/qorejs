#!/usr/bin/env qorejs
// lib/qr.js — QR Code encoder. The matrices were checked module by module
// against a reference encoder (segno) for every version 1-40, every level and
// every mask, and decoded with OpenCV; what runs here is a sample of that,
// with no dependency: one full matrix, the version boundaries, the errors.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var qr = require("../lib/qr.js");
var LV = { L: 0, M: 1, Q: 3, H: 2 };       // the level's 2 format bits

function rows(code) {
    var out = [];
    for (var y = 0; y < code.size; y++) {
        var s = "";
        for (var x = 0; x < code.size; x++) s += code.dark(x, y) ? "#" : ".";
        out.push(s);
    }
    return out;
}
function as(n) { return new Array(n + 1).join("a"); }   // n bytes

// 1. A known code: http://cm4.local:4242/ at the default level.
var c = qr.encode("http://cm4.local:4242/");
assert(c.version === 2 && c.level === "M" && c.mask === 2, "version 2, level M, mask 2: " +
       c.version + " " + c.level + " " + c.mask);
assert(c.size === 25, "size 25: " + c.size);
assert(rows(c).join("\n") === [
    "#######...##..#...#######",
    "#.....#...#.#.##..#.....#",
    "#.###.#.###.......#.###.#",
    "#.###.#.###.##..#.#.###.#",
    "#.###.#.##.#..#...#.###.#",
    "#.....#.##..##.#..#.....#",
    "#######.#.#.#.#.#.#######",
    "........#####..##........",
    "#.#####..#..##....#####..",
    ".##.##.#.#..#.#.##.....#.",
    "##.#.###..##..######.#.##",
    "#.##.....#..#..#..###...#",
    ".#########...#.#..#.#.###",
    "##.#...#.#..#.#.#..#.#.#.",
    "#...####.#...#.###.###.##",
    "#.##.#..#...#........#..#",
    "#.###.#.##..##.######.#..",
    "........###..#.##...###..",
    "#######..#.####.#.#.#####",
    "#.....#.#..#..#.#...##...",
    "#.###.#.####...##########",
    "#.###.#.#...##..###.#.###",
    "#.###.#.##...##.#..#..#.#",
    "#.....#...#.##.###.###..#",
    "#######.##..#.#...#######"
].join("\n"), "the matrix of http://cm4.local:4242/");

// 2. Version boundaries (byte mode): the ISO 18004 capacities — the most
//    bytes a version takes at each level, and one more moving to the next.
var CAP = {                                    // [level] = { version: bytes }
    L: { 1: 17, 2: 32, 3: 53, 9: 230, 10: 271, 20: 858, 21: 929, 39: 2809, 40: 2953 },
    M: { 1: 14, 2: 26, 3: 42, 9: 180, 10: 213, 20: 666, 21: 711, 39: 2213, 40: 2331 },
    Q: { 1: 11, 2: 20, 3: 32, 9: 130, 10: 151, 20: 482, 21: 509, 39: 1579, 40: 1663 },
    H: { 1: 7, 2: 14, 3: 24, 9: 98, 10: 119, 20: 382, 21: 403, 39: 1219, 40: 1273 }
};
Object.keys(CAP).forEach(function (l) {
    Object.keys(CAP[l]).forEach(function (v) {
        var n = CAP[l][v], got = qr.encode(as(n), l);
        assert(got.version === Number(v), l + " " + n + " bytes: version " + got.version +
               ", expected " + v);
        assert(got.size === Number(v) * 4 + 17, l + " v" + v + " size " + got.size);
        if (Number(v) < 40)
            assert(qr.encode(as(n + 1), l).version === Number(v) + 1,
                   l + " " + (n + 1) + " bytes: version " + qr.encode(as(n + 1), l).version +
                   ", expected " + (Number(v) + 1));
    });
});

// 3. Too long, unknown level, bad mask.
var msg = "";
try { qr.encode(as(2954), "L"); } catch (e) { msg = e.message; }
assert(msg === "QR Code: 2954 bytes do not fit at level L (at most 2953)", "too long: " + msg);
msg = "";
try { qr.encode(as(2332), "M"); } catch (e) { msg = e.message; }
assert(msg.indexOf("(at most 2331)") >= 0, "too long at M: " + msg);
msg = "";
try { qr.encode("x", "X"); } catch (e) { msg = e.message; }
assert(msg.indexOf("unknown error correction level X") >= 0, "unknown level: " + msg);
msg = "";
try { qr.encode("x", "M", 8); } catch (e) { msg = e.message; }
assert(msg.indexOf("mask must be 0-7") >= 0, "bad mask: " + msg);

// 4. UTF-8: a byte mode segment carries the UTF-8 bytes, not UTF-16 units.
//    "héllo€" is 1+2+4+4 = h(1) e(1) é(2) l l o(3) €(3) = 9 bytes: version 1
//    at M holds 14; "é".repeat(8) is 16 bytes: version 2.
assert(qr.encode("héllo€", "M").version === 1, "9 UTF-8 bytes fit version 1");
assert(qr.encode(new Array(9).join("é"), "M").version === 2, "16 UTF-8 bytes need version 2");
assert(qr.encode("😀", "M").version === 1, "an astral character is 4 bytes, one unit");

// 5. A fixed mask: recorded in the code, and each of the eight gives a
//    different matrix (the mask, and the format bits naming it).
var seen = {};
for (var m = 0; m < 8; m++) {
    var k = qr.encode("http://cm4.local:4242/", "M", m);
    assert(k.mask === m, "mask recorded: " + k.mask);
    seen[rows(k).join("\n")] = true;
}
assert(Object.keys(seen).length === 8, "8 distinct codes for 8 masks: " + Object.keys(seen).length);
// The level, too, is in the format bits: same payload, four matrices.
seen = {};
["L", "M", "Q", "H"].forEach(function (l) { seen[rows(qr.encode("x", l, 0)).join("\n")] = true; });
assert(Object.keys(seen).length === 4, "4 distinct codes for 4 levels");

// 6. Terminal rendering: half blocks over a quiet zone. Text line 4 is code
//    rows 4 (top half) and 5 (bottom half) at the default quiet zone of 4.
var text = qr.render(c), lines = text.split("\n");
var BLOCKS = " \u2580\u2584\u2588\n";      // space, upper half, lower half, full, newline
assert(lines.length === Math.ceil((25 + 8) / 2), "17 lines: " + lines.length);
assert(lines[0] === new Array(34).join(" "), "the quiet zone is blank");
assert(lines[16] === lines[0], "the quiet zone is blank below");
assert(new RegExp("^[" + BLOCKS + "]+$").test(text), "only space and the three half blocks");
// Code columns 0-10 of rows 4 (top) and 5 (bottom), and 8-12 of rows 6/7.
var TOP = "\u2588 \u2580\u2580\u2580 \u2588 \u2588\u2588 ";
var UNDER = "\u2588\u2584\u2588\u2584\u2588";
assert(lines[4].slice(4, 15) === TOP, "rows 4-5 as half blocks: " + JSON.stringify(lines[4].slice(4, 15)));
assert(lines[5].slice(12, 17) === UNDER, "rows 6-7 as half blocks: " + JSON.stringify(lines[5].slice(12, 17)));
// Inverse, for a terminal that writes light on dark: each half that was drawn is not, and
// the other way round. A module is light exactly where something is drawn, the frame too.
var inv = qr.render(c, { inverse: true }).split("\n");
assert(inv.length === lines.length, "as many lines");
for (var ly = 0; ly < inv.length * 2; ly++)
    for (var lx = 0; lx < 33; lx++) {
        var glyph = inv[ly >> 1][lx], x0 = lx - 4, y0 = ly - 4;
        var drawn = glyph === "\u2588" || glyph === (ly & 1 ? "\u2584" : "\u2580");
        var dark0 = x0 >= 0 && y0 >= 0 && x0 < 25 && y0 < 25 && c.dark(x0, y0);
        assert(drawn === !dark0, "inverse at " + lx + "," + ly + ": " + JSON.stringify(glyph));
    }
assert(qr.render(c, { quiet: 0 }).split("\n")[0].slice(0, 7) === "\u2588\u2580\u2580\u2580\u2580\u2580\u2588",
       "no quiet zone: the finder's top edge over its light ring");

// 7. SVG: one path, a module per subpath.
var svg = qr.toSvg(c, 4), dark = 0;
for (var y = 0; y < c.size; y++) for (var x = 0; x < c.size; x++) if (c.dark(x, y)) dark++;
assert(svg.indexOf('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 132 132">') === 0,
       "svg header with the quiet zone: " + svg.slice(0, 70));
assert(svg.slice(-6) === "</svg>", "svg closes");
assert((svg.match(/h4v4h-4z/g) || []).length === dark, "one subpath per dark module");
console.log("ok: QR Code encoder");
