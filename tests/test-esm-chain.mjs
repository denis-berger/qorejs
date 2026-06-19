import { value, combined } from "./fixtures/esm-mod-chain.mjs";

if (value !== 20) { console.error("FAIL: value=" + value); exit(1); }
if (combined() !== "chain=20") { console.error("FAIL: combined=" + combined()); exit(1); }

console.log("esm chain: OK");
exit(0);
