// Half of a require cycle: a → b → a. The second require of `a` from
// inside `b` should see the tentative exports object (with `aOnly`) before
// this file finishes, but NOT `aLate` yet.
exports.aOnly = "a-only";
exports.bSnapshot = require("./cycle-b.js").snapshot;
exports.aLate = "a-late";
