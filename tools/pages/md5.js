// MD5 of a byte array (Uint8Array or a plain array of 0..255), as 32 lowercase hex digits.
// esptool-js verifies every written image against the chip's own MD5 only when it is given
// one, and browsers have none built in. Written in plain ES3 on purpose so the same file is
// tested outside a browser (Windows Script Host) against Python's hashlib; see
// tools/publish-pages.py. RFC 1321.
var orbMd5 = (function () {
    var S = [7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
             5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
             4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
             6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21];
    var K = [];
    for (var i = 0; i < 64; i++) K[i] = Math.floor(Math.abs(Math.sin(i + 1)) * 4294967296) | 0;
    function add(a, b) { return (a + b) | 0; }
    function rol(x, c) { return (x << c) | (x >>> (32 - c)); }
    function hex(x) {
        var s = "", b;
        for (var j = 0; j < 4; j++) { b = (x >>> (j * 8)) & 255; s += (b < 16 ? "0" : "") + b.toString(16); }
        return s;
    }
    return function (bytes) {
        var n = bytes.length, a0 = 0x67452301, b0 = 0xefcdab89 | 0, c0 = 0x98badcfe | 0, d0 = 0x10325476;
        var total = ((n + 8) >>> 6) + 1, M = [], w, off, k;
        // one 64-byte block at a time, padding built on the fly so no copy of the image is made
        for (var blk = 0; blk < total; blk++) {
            for (w = 0; w < 16; w++) {
                M[w] = 0;
                for (k = 0; k < 4; k++) {
                    off = blk * 64 + w * 4 + k;
                    var v = off < n ? bytes[off] : (off === n ? 0x80 : 0);
                    M[w] |= v << (k * 8);
                }
            }
            if (blk === total - 1) { M[14] = (n * 8) | 0; M[15] = Math.floor(n / 536870912) | 0; }
            var A = a0, B = b0, C = c0, D = d0, F, g;
            for (var t = 0; t < 64; t++) {
                if (t < 16)      { F = (B & C) | (~B & D); g = t; }
                else if (t < 32) { F = (D & B) | (~D & C); g = (5 * t + 1) % 16; }
                else if (t < 48) { F = B ^ C ^ D;          g = (3 * t + 5) % 16; }
                else             { F = C ^ (B | ~D);       g = (7 * t) % 16; }
                F = add(add(add(F, A), K[t]), M[g]);
                A = D; D = C; C = B; B = add(B, rol(F, S[t]));
            }
            a0 = add(a0, A); b0 = add(b0, B); c0 = add(c0, C); d0 = add(d0, D);
        }
        return hex(a0) + hex(b0) + hex(c0) + hex(d0);
    };
})();
