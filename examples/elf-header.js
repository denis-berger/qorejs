#!/usr/bin/env qorejs
// Parse an ELF header with QDataStream — magic, class, endianness, type,
// machine, entry point. Demonstrates endian-aware binary struct unpacking
// (Tier-2 #13): read the e_ident raw, then set the stream's byte order from
// the file's own EI_DATA byte before reading the typed fields.
//
//   qorejs examples/elf-header.js [path]      # default: /bin/ls
//   qorejs examples/elf-header.js ./build/qorejs

var path = argv[1] || "/bin/ls";

var f = new QFile(path);
if (!f.open(QIODevice.ReadOnly)) {
    console.error("cannot open:", path, f.errorString());
    exit(1);
}
var head = f.read(64);     // ELF64 header is 64 bytes; ELF32 fits too
f.close();

var r = new QDataStream(head);
var ei = new Uint8Array(r.readBytes(16));   // e_ident, raw

// Magic: 0x7f 'E' 'L' 'F'.
if (ei.length < 16 || ei[0] !== 0x7f || ei[1] !== 0x45 || ei[2] !== 0x4c || ei[3] !== 0x46) {
    console.error("not an ELF file (bad magic)");
    exit(1);
}

var eiClass = ei[4];        // 1 = 32-bit, 2 = 64-bit
var eiData  = ei[5];        // 1 = little-endian, 2 = big-endian
r.setByteOrder(eiData === 2 ? QDataStream.BigEndian : QDataStream.LittleEndian);

// Header fields after e_ident.
var eType    = r.readUInt16();
var eMachine = r.readUInt16();
var eVersion = r.readUInt32();
var eEntry   = (eiClass === 2) ? r.readUInt64() : r.readUInt32();

var CLASSES = { 1: "ELF32", 2: "ELF64" };
var ENDIAN  = { 1: "little-endian", 2: "big-endian" };
var TYPES = { 1: "REL (relocatable)", 2: "EXEC (executable)",
              3: "DYN (shared/PIE)", 4: "CORE" };
// RPi-relevant machines highlighted (CM3+/CM4S = ARM, AARCH64).
var MACHINES = {
    3: "x86", 8: "MIPS", 20: "PowerPC", 40: "ARM",
    62: "x86_64", 183: "AArch64", 243: "RISC-V"
};

function lookup(map, key) { return key in map ? map[key] : "unknown (" + key + ")"; }

console.log("file:       " + path);
console.log("class:      " + lookup(CLASSES, eiClass));
console.log("data:       " + lookup(ENDIAN, eiData));
console.log("type:       " + lookup(TYPES, eType));
console.log("machine:    " + lookup(MACHINES, eMachine));
console.log("version:    " + eVersion);
console.log("entry:      0x" + eEntry.toString(16));
exit(0);
