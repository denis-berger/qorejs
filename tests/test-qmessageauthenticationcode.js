#!/usr/bin/env qorejs
// QMessageAuthenticationCode — HMAC, same shape as QCryptographicHash
// (incremental + one-shot hash/hashHex statics). RFC 4231 test vectors.
var t = require("../lib/test");

t.run("one-shot hashHex, RFC 4231 case 2 (HMAC-SHA256)", function () {
    t.equal(QMessageAuthenticationCode.hashHex("what do ya want for nothing?", "Jefe",
                                               QCryptographicHash.Sha256),
            "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", "case 2");
});

t.run("incremental equals one-shot; reset; setKey", function () {
    var m = new QMessageAuthenticationCode(QCryptographicHash.Sha256, "Jefe");
    m.addData("what do ya want ");
    m.addData("for nothing?");
    t.equal(m.resultHex(), "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843",
            "split addData");
    m.reset();
    m.setKey("Jefe");
    m.addData("what do ya want for nothing?");
    t.equal(Bytes.toHex(m.result()), "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843",
            "result() bytes after reset + setKey");
});

t.run("RFC 4231 case 1 (binary key) + SHA-512", function () {
    var key = Bytes.fromHex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b");
    t.equal(QMessageAuthenticationCode.hashHex("Hi There", key, QCryptographicHash.Sha256),
            "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", "sha256");
    t.equal(QMessageAuthenticationCode.hashHex("Hi There", key, QCryptographicHash.Sha512),
            "87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b30545e17cde" +
            "daa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f1702e696c203a126854", "sha512");
});

t.summary();
