#!/usr/bin/env qorejs
// args: alpha beta
// Run as: qorejs tests/test_argv.js alpha beta
// Validates argv shape, __filename/__dirname absolute paths, shebang strip
// (file starts with `#!` but evaluation succeeds without a syntax error).
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

assert(Array.isArray(argv),           "argv is array");
assert(argv.length >= 1,              "argv has at least script");
assert(typeof argv[0] === "string",   "argv[0] is string");
assert(argv[0].endsWith("test_argv.js"), "argv[0] ends with script name: " + argv[0]);

// Extra args supplied by run_tests.sh — see harness invocation.
assert(argv[1] === "alpha", "argv[1] == alpha, got " + argv[1]);
assert(argv[2] === "beta",  "argv[2] == beta,  got " + argv[2]);

assert(typeof __filename === "string",                       "__filename is string");
assert(__filename.startsWith("/"),                           "__filename absolute");
assert(__filename.endsWith("/tests/test_argv.js"),           "__filename tail: " + __filename);

assert(typeof __dirname === "string",                        "__dirname is string");
assert(__dirname.startsWith("/"),                            "__dirname absolute");
assert(__dirname.endsWith("/tests"),                         "__dirname tail: " + __dirname);

console.log("OK: argv");
exit(0);
