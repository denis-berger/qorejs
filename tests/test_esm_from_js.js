// Test importModule() from a CommonJS (.js) script.
var mod = importModule("./fixtures/esm_mod.mjs");
if (mod.name !== "esm_mod") { console.error("FAIL: name"); exit(1); }
if (mod.greet("test") !== "hello test") { console.error("FAIL: greet"); exit(1); }

// Test caching: second call returns the same object.
var mod2 = importModule("./fixtures/esm_mod.mjs");
if (mod !== mod2) { console.error("FAIL: cache"); exit(1); }

console.log("esm from js: OK");
exit(0);
