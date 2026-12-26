#!/usr/bin/env qorejs
// Crypto must not be predictable (review finding R12-2). It was a Mersenne Twister: 624
// numbers of it are its whole state, and here the next ones are worked out from them.
var N = 624, bytes = new Uint8Array(Crypto.randomBytes(N * 4)), next = new Uint8Array(Crypto.randomBytes(16));
function word(b, i) { return (b[i * 4] | b[i * 4 + 1] << 8 | b[i * 4 + 2] << 16 | b[i * 4 + 3] << 24) >>> 0; }

function undoRight(y, s) { var x = y; for (var i = 0; i < 32; i += s) x = y ^ (x >>> s); return x; }
function undoLeft(y, s, m) { var x = y; for (var i = 0; i < 32; i += s) x = y ^ ((x << s) & m); return x; }
var state = [], i;
for (i = 0; i < N; ++i)
    state.push(undoRight(undoLeft(undoLeft(undoRight(word(bytes, i), 18), 15, 0xefc60000), 7, 0x9d2c5680), 11));

var hits = 0;
for (i = 0; i < 4; ++i) {
    var y = (state[i] & 0x80000000) | (state[i + 1] & 0x7fffffff);
    y = state[i + 397] ^ (y >>> 1) ^ (y & 1 ? 0x9908b0df : 0);
    y ^= y >>> 11; y ^= (y << 7) & 0x9d2c5680; y ^= (y << 15) & 0xefc60000; y ^= y >>> 18;
    if ((y >>> 0) === word(next, i)) ++hits;
}
var ok = !hits;
if (hits) console.error("FAIL: " + hits + " of 4 numbers were predicted");

// All sizes, and all bytes of them.
[0, 1, 3, 4, 5, 63, 64, 1000].forEach(function (n) {
    var seen = new Uint8Array(n);
    for (var k = 0; k < 40; ++k) {
        var b = new Uint8Array(Crypto.randomBytes(n));
        if (b.length !== n) { ok = false; console.error("FAIL: " + b.length + " bytes for " + n); }
        for (var j = 0; j < n; ++j) seen[j] |= b[j];
    }
    for (var m = 0; m < n; ++m)
        if (!seen[m]) { ok = false; console.error("FAIL: byte " + m + " of " + n + " is always 0"); }
});
for (i = 0; i < 2000; ++i) {
    var a = Crypto.randomInt(6), c = Crypto.randomInt(-3, 4), d = Crypto.randomDouble();
    if (a < 0 || a > 5 || c < -3 || c > 3 || d < 0 || d >= 1) { ok = false; console.error("FAIL: out of range", a, c, d); break; }
}
// Bounds above 32 bit used to wrap (R12-26).
var big = Crypto.randomInt(5e9, 5e9 + 3);
if (big < 5e9 || big > 5e9 + 2 || Crypto.randomInt(-5, -4) !== -5 || Crypto.randomInt(0) !== 0) {
    ok = false;
    console.error("FAIL: large, negative or no range", big);
}
if (ok) print("OK");
exit(ok ? 0 : 1);
