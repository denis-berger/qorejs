#!/usr/bin/env qorejs
// Demonstrate QSaveFile atomic writes: commit() replaces the target
// atomically; cancelWriting() leaves the original untouched.

var tmp = new QTemporaryDir();
var path = tmp.filePath("config.ini");

// Write the initial file.
var init = new QFile(path);
init.open(QIODevice.WriteOnly);
var ts = new QTextStream(init);
ts.write("[service]\nhost=old-host\nport=8080\n");
ts.flush();
init.close();
console.log("Original:", new QFile(path).exists() ? "exists" : "missing");

// --- Commit path ---
var sf = new QSaveFile(path);
sf.open(QIODevice.WriteOnly);
var ts2 = new QTextStream(sf);
ts2.write("[service]\nhost=new-host\nport=9090\n");
ts2.flush();
sf.commit();

var f = new QFile(path);
f.open(QIODevice.ReadOnly);
console.log("After commit:\n" + f.readAll().toString().trim());
f.close();

// --- Cancel path ---
var sf2 = new QSaveFile(path);
sf2.open(QIODevice.WriteOnly);
var ts3 = new QTextStream(sf2);
ts3.write("CORRUPTED DATA");
ts3.flush();
sf2.cancelWriting();
sf2.commit();  // no-op after cancel

var f2 = new QFile(path);
f2.open(QIODevice.ReadOnly);
console.log("After cancel (original preserved):\n" + f2.readAll().toString().trim());
f2.close();

tmp.remove();
exit(0);
