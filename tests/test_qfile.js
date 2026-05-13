#!/usr/bin/env dosjs
// QFile via the JsFile wrapper. Covers: existence check, open/close,
// readAll → ArrayBuffer, write+read round-trip in a tmp file, size, atEnd,
// remove, and that QIODevice.* flags compose with bitwise-OR.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// 1. Existence on a known file in /proc.
const cpu = new QFile("/proc/cpuinfo");
assert(cpu.exists(), "/proc/cpuinfo should exist");
assert(cpu.open(QIODevice.ReadOnly | QIODevice.Text), "open cpuinfo: " + cpu.errorString());
assert(cpu.isOpen(), "isOpen after open");
const buf = cpu.readAll();
assert(buf.constructor.name === "ArrayBuffer", "readAll returns ArrayBuffer");
const text = buf.toString();
assert(text.length > 0, "cpuinfo text non-empty");
assert(text.includes("processor"), "cpuinfo contains 'processor'");
cpu.close();
assert(!cpu.isOpen(), "isOpen false after close");

// 2. Round-trip write/read with a tmp file.
const tmpPath = "/tmp/dosjs-test-qfile-" + Date.now() + ".txt";
const w = new QFile(tmpPath);
assert(w.open(QIODevice.WriteOnly | QIODevice.Truncate),
       "open for write: " + w.errorString());
const payload = "hello\nfrom\ndosjs\n";
const bytes = new Uint8Array(payload.length);
for (let i = 0; i < payload.length; i++) bytes[i] = payload.charCodeAt(i);
const written = w.write(bytes.buffer);
assert(written === payload.length, "wrote " + payload.length + " bytes, got " + written);
w.close();

// 3. Read it back.
const r = new QFile(tmpPath);
assert(r.exists(), "tmp file exists after write");
assert(r.size() === payload.length, "size matches: " + r.size());
assert(r.open(QIODevice.ReadOnly), "reopen: " + r.errorString());
const got = r.readAll().toString();
assert(got === payload, "round-trip content: got '" + got + "'");
assert(r.atEnd(), "atEnd after readAll");
r.close();

// 4. Remove cleans up.
assert(r.remove(), "remove tmp file");
assert(!r.exists(), "tmp file gone after remove");

// 5. Open failure path: nonexistent file in ReadOnly mode.
const bad = new QFile("/no/such/path/seriously/" + Date.now());
assert(!bad.open(QIODevice.ReadOnly), "open nonexistent should fail");
assert(bad.errorString().length > 0, "errorString populated");

// 6. fileName / setFileName.
const f = new QFile();
f.setFileName("/etc/hostname");
assert(f.fileName() === "/etc/hostname", "setFileName/fileName");

console.log("OK: qfile");
exit(0);
