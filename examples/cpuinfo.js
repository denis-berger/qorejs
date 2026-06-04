#!/usr/bin/env qorejs
// Pull out per-CPU model names from /proc/cpuinfo. Showcase: QFile +
// QIODevice flags + ArrayBuffer.toString() interop.
const f = new QFile("/proc/cpuinfo");
if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) {
    console.error("open failed:", f.errorString());
    exit(1);
}
const models = f.readAll().toString()
    .split("\n")
    .filter(l => l.startsWith("model name"))
    .map(l => l.split(":")[1].trim());
f.close();

console.log("CPUs:", models.length);
models.forEach((m, i) => console.log(`  [${i}] ${m}`));
