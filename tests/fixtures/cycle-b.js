// Re-requires cycle-a.js mid-load. Captures what cycle-a exports at this
// moment (should have aOnly, not aLate).
const a = require("./cycle-a.js");
exports.snapshot = { hasAOnly: a.aOnly === "a-only", hasALate: "aLate" in a };
