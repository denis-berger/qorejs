import { base, double } from "./esm_mod_b.mjs";
export const value = double(base);
export function combined() { return "chain=" + value; }
