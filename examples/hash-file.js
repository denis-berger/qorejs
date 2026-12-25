#!/usr/bin/env qorejs
// Compute a cryptographic hash of a file. Streams through
// QCryptographicHash.addData in chunks for memory efficiency.
//
// Showcases: QCommandLineParser (a value option + a flag + auto-help),
//            QCryptographicHash algorithm enum, QByteArray chunk streaming.
//
//   qorejs examples/hash-file.js [-a ALGO] [--base64] PATH
//   qorejs examples/hash-file.js -a sha512 /etc/hostname
//   qorejs examples/hash-file.js --base64 README.md
//   qorejs examples/hash-file.js --help

function main() {
    var ALGOS = {
        md5:    QCryptographicHash.Md5,
        sha1:   QCryptographicHash.Sha1,
        sha256: QCryptographicHash.Sha256,
        sha512: QCryptographicHash.Sha512,
    };

    var p = new QCommandLineParser();
    p.setApplicationDescription("Compute a cryptographic hash of a file.");
    p.addHelpOption();
    p.addOption(new QCommandLineOption(["a", "algorithm"],
        "md5 | sha1 | sha256 | sha512", "algo", "sha256"));
    p.addOption(new QCommandLineOption("base64", "emit base64 instead of hex"));
    p.addPositionalArgument("path", "file to hash");
    // process() prints --help/errors and defers the exit; it returns true when
    // it handled one of those, so bail here — qorejs exits are deferred
    // (plans/done/015-hard-exit.md) and the body below would otherwise run after help.
    if (p.process(argv)) return;

    var pos = p.positionalArguments();
    if (pos.length < 1) {
        console.error("hash-file: PATH is required (see --help)");
        exit(1);
        return;
    }
    var path = pos[0];

    var algoName = p.value("algorithm");
    if (!(algoName in ALGOS)) {
        console.error("hash-file: unknown algorithm '" + algoName +
                      "' (md5|sha1|sha256|sha512)");
        exit(1);
        return;
    }

    var f = new QFile(path);
    if (!f.open(QIODevice.ReadOnly)) {
        console.error("Cannot open:", path, f.errorString());
        exit(1);
        return;
    }

    var h = new QCryptographicHash(ALGOS[algoName]);
    var CHUNK = 65536;
    do {
        var chunk = f.read(CHUNK);
        if (chunk.byteLength === 0) break;
        h.addData(chunk);
    } while (chunk.byteLength === CHUNK);
    f.close();

    // h.result() is a QByteArray (ArrayBuffer in JS); Bytes.toBase64 accepts it.
    var digest = p.isSet("base64") ? Bytes.toBase64(h.result()) : h.resultHex();
    console.log(digest + "  " + path);
    exit(0);
}

main();
