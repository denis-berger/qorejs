#!/usr/bin/env qorejs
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
const tmpPath = "/tmp/qorejs-test-qfile-" + Date.now() + ".txt";
const w = new QFile(tmpPath);
assert(w.open(QIODevice.WriteOnly | QIODevice.Truncate),
       "open for write: " + w.errorString());
const payload = "hello\nfrom\nqorejs\n";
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

// Helper used by sections 7-12.
function mkBytes(s) {
    const b = new Uint8Array(s.length);
    for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i);
    return b;
}

// 7. read(max) — partial read returns exactly the requested byte count.
const tmp7 = "/tmp/qorejs-test-qfile7-" + Date.now() + ".bin";
const fw7 = new QFile(tmp7);
fw7.open(QIODevice.WriteOnly);
fw7.write(mkBytes("ABCDEFGHIJKLMNOPQRST").buffer); // 20 bytes
fw7.close();
const fr7 = new QFile(tmp7);
assert(fr7.open(QIODevice.ReadOnly), "read(max): open");
assert(fr7.pos() === 0, "pos at start: " + fr7.pos());
const chunk7 = fr7.read(5);
assert(chunk7.toString() === "ABCDE", "read(5) content: " + chunk7.toString());
assert(fr7.pos() === 5, "pos after read(5): " + fr7.pos());
assert(fr7.readAll().toString() === "FGHIJKLMNOPQRST", "readAll remainder");
assert(fr7.atEnd(), "atEnd after full read");
fr7.close();
assert(fr7.remove(), "remove tmp7");

// 8. readLine() — reads one newline-terminated line at a time.
const tmp8 = "/tmp/qorejs-test-qfile8-" + Date.now() + ".txt";
const fw8 = new QFile(tmp8);
fw8.open(QIODevice.WriteOnly);
fw8.write(mkBytes("line1\nline2\nline3\n").buffer);
fw8.close();
const fr8 = new QFile(tmp8);
assert(fr8.open(QIODevice.ReadOnly | QIODevice.Text), "readLine: open");
assert(fr8.readLine().toString() === "line1\n", "readLine 1");
assert(fr8.readLine().toString() === "line2\n", "readLine 2");
assert(fr8.readLine().toString() === "line3\n", "readLine 3");
assert(fr8.atEnd(), "atEnd after 3 lines");
fr8.close();
assert(fr8.remove(), "remove tmp8");

// 9. seek() + pos() — random access within a file.
const tmp9 = "/tmp/qorejs-test-qfile9-" + Date.now() + ".bin";
const fw9 = new QFile(tmp9);
fw9.open(QIODevice.WriteOnly);
fw9.write(mkBytes("0123456789").buffer);
fw9.close();
const fr9 = new QFile(tmp9);
assert(fr9.open(QIODevice.ReadOnly), "seek/pos: open");
assert(fr9.seek(5), "seek(5)");
assert(fr9.pos() === 5, "pos after seek(5): " + fr9.pos());
assert(fr9.readAll().toString() === "56789", "read after seek(5)");
assert(fr9.seek(0), "seek back to 0");
assert(fr9.pos() === 0, "pos after seek(0): " + fr9.pos());
fr9.close();
assert(fr9.remove(), "remove tmp9");

// 10. flush() — returns true on an open writable file.
const tmp10 = "/tmp/qorejs-test-qfile10-" + Date.now() + ".txt";
const fw10 = new QFile(tmp10);
assert(fw10.open(QIODevice.WriteOnly), "flush: open");
fw10.write(mkBytes("test").buffer);
assert(fw10.flush(), "flush returns true");
fw10.close();
assert(fw10.remove(), "remove tmp10");

// 11. QIODevice.Append — successive opens accumulate content.
const tmp11 = "/tmp/qorejs-test-qfile11-" + Date.now() + ".txt";
const fw11a = new QFile(tmp11);
assert(fw11a.open(QIODevice.WriteOnly), "append: initial write open");
fw11a.write(mkBytes("hello\n").buffer);
fw11a.close();
const fw11b = new QFile(tmp11);
assert(fw11b.open(QIODevice.Append), "append: open with Append flag");
fw11b.write(mkBytes("world\n").buffer);
fw11b.close();
const fr11 = new QFile(tmp11);
assert(fr11.open(QIODevice.ReadOnly), "append: verify open");
assert(fr11.readAll().toString() === "hello\nworld\n", "append: content accumulated");
fr11.close();
assert(fr11.remove(), "append: remove");

// 12. QIODevice.Unbuffered, QIODevice.NewOnly, QIODevice.ExistingOnly —
//     flag values are accessible and compose correctly with bitwise OR.
assert(QIODevice.Unbuffered  > 0, "Unbuffered > 0: "  + QIODevice.Unbuffered);
assert(QIODevice.NewOnly     > 0, "NewOnly > 0: "     + QIODevice.NewOnly);
assert(QIODevice.ExistingOnly > 0, "ExistingOnly > 0: " + QIODevice.ExistingOnly);
const composed = QIODevice.WriteOnly | QIODevice.Unbuffered;
assert((composed & QIODevice.Unbuffered) !== 0, "Unbuffered survives bitwise OR");

// 13. QIODevice.NewOnly — succeeds on new file, fails on existing.
const tmp13 = "/tmp/qorejs-test-qfile13-" + Date.now() + ".txt";
const fn13 = new QFile(tmp13);
assert(!fn13.exists(), "NewOnly: file absent initially");
assert(fn13.open(QIODevice.WriteOnly | QIODevice.NewOnly), "NewOnly: open new file");
fn13.close();
assert(!fn13.open(QIODevice.WriteOnly | QIODevice.NewOnly), "NewOnly: fails on existing");
assert(fn13.remove(), "NewOnly: remove");

// 14. QIODevice.ExistingOnly — fails for absent file, ok for existing.
const fe14a = new QFile("/tmp/qorejs-noexist-" + Date.now() + ".txt");
assert(!fe14a.open(QIODevice.ReadOnly | QIODevice.ExistingOnly), "ExistingOnly: fails on absent");
const fe14b = new QFile("/etc/hostname");
assert(fe14b.open(QIODevice.ReadOnly | QIODevice.ExistingOnly), "ExistingOnly: ok on existing");
fe14b.close();

console.log("OK: qfile");
exit(0);
