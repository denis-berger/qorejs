#!/usr/bin/env qorejs
function assert(cond, msg) {
    if (!cond) { console.error("FAIL:", msg); exit(1); }
}

// 1. Relative .js with module.exports = function.
const greet = require("./fixtures/greet.js");
assert(typeof greet === "function", "greet is a function");
const out = greet("qorejs");
assert(out.indexOf("hello, qorejs") === 0, "greet output");
assert(out.indexOf("fixtures/greet.js") > 0,
       "__filename injected into module: " + out);

// 2. Extension omitted — resolver tries .js.
const greet2 = require("./fixtures/greet");
assert(greet2 === greet, "extension-omitted resolves to same cached module");

// 3. .json file parses to an object.
const data = require("./fixtures/data.json");
assert(data.answer === 42, "json answer");
assert(Array.isArray(data.list) && data.list.length === 3, "json list");

// 4. Cache identity: same path → same exports object.
const greetAgain = require("./fixtures/greet.js");
assert(greetAgain === greet, "cache returns same exports");

// 5. Cycle: a → b → a. b should see a's tentative exports
//    (aOnly present, aLate not yet).
const a = require("./fixtures/cycle-a.js");
assert(a.aOnly  === "a-only",  "cycle: aOnly present after full load");
assert(a.aLate  === "a-late",  "cycle: aLate present after full load");
assert(a.bSnapshot.hasAOnly  === true,  "cycle: b saw aOnly mid-load");
assert(a.bSnapshot.hasALate  === false, "cycle: b did NOT see aLate mid-load");

// 6. Missing module — throws.
let threw = false;
try { require("./this-does-not-exist.js"); }
catch (e) { threw = true; }
assert(threw, "missing require should throw");

console.log("OK: require");
exit(0);
