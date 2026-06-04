#!/usr/bin/env qorejs
// Application module using esm-lib.mjs. Run as the .mjs main script.
// qorejs examples/esm-app.mjs
import { APP_NAME, formatNow, readLine } from "./esm-lib.mjs";

console.log(APP_NAME + " starting at " + formatNow());
console.log("hostname:", readLine("/proc/sys/kernel/hostname"));
exit(0);
