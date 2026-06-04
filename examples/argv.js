#!/usr/bin/env qorejs
// Trivial argv inspection — like Node's process.argv.
console.log("script:    ", argv[0]);
console.log("__filename:", __filename);
console.log("__dirname: ", __dirname);
console.log("args:      ", argv.slice(1));
if (argv.length === 1) {
    console.log("(no extra args — try: qorejs examples/argv.js a b c)");
}
