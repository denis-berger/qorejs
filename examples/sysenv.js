#!/usr/bin/env qorejs
// Process/environment report + a random run token — the kind of preamble a
// deployment or cron script prints to its log.
// Showcases: the host-portable Qore singletons `Sys`, `Crypto`, `Bytes`
// (same objects reachable via `import Qore` in QML / qoreml).

// --- Sys: process identity (os.getpid / os.getcwd / process.env) ---
console.log("pid:    ", Sys.pid);
console.log("host:   ", Sys.hostname());
console.log("cwd:    ", Sys.cwd());
console.log("user:   ", Sys.getenv("USER", "<unknown>"));
console.log("shell:  ", Sys.which("sh") || "<not found>");

// --- Crypto: ids + secure random (uuid / secrets) ---
var runId = Crypto.randomUUID();
console.log("run id: ", runId);
console.log("token:  ", Bytes.toHex(Crypto.randomBytes(16)));   // 32 hex chars
console.log("dice:   ", Crypto.randomInt(1, 7));                 // 1..6

// --- Bytes: base64 a small payload (base64 / Buffer) ---
var payload = "qorejs run " + runId;
var b64 = Bytes.toBase64(payload);
console.log("payload:", b64);
console.log("decoded:", Bytes.fromBase64(b64).toString());

exit(0);
