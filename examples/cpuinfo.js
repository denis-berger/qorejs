#!/usr/bin/env qorejs
// One line per CPU from /proc/cpuinfo. Showcase: QFile + QIODevice flags +
// ArrayBuffer.toString() interop.
function main() {
    const f = new QFile("/proc/cpuinfo");
    if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) {
        console.error("open failed:", f.errorString());
        exit(1);
        return;
    }
    // One block of "name : value" lines per CPU. A Raspberry Pi adds one about the board.
    const cpus = f.readAll().toString().split("\n\n").map(block => {
        const fields = {};
        block.split("\n").forEach(l => {
            const colon = l.indexOf(":");
            if (colon > 0) fields[l.slice(0, colon).trim()] = l.slice(colon + 1).trim();
        });
        return fields;
    }).filter(fields => "processor" in fields);
    f.close();

    // 64-bit ARM has numbers in place of a name.
    const name = c => c["model name"] ||
        (c["CPU part"] ? `ARM implementer ${c["CPU implementer"]}, part ${c["CPU part"]}` : "unknown");

    console.log("CPUs:", cpus.length);
    cpus.forEach((c, i) => console.log(`  [${i}] ${name(c)}`));
}

main();
