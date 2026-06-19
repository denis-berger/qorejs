import { base, double } from "./esm-mod-b.mjs";
export const value = double(base);
export function combined() { return "chain=" + value; }
