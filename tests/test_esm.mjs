import { name, greet } from "./fixtures/esm_mod.mjs";

if (name !== "esm_mod") { console.error("FAIL: name"); exit(1); }
if (greet("world") !== "hello world") { console.error("FAIL: greet"); exit(1); }

console.log("esm basic: OK");
exit(0);
