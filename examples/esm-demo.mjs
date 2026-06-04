// ES module demo — demonstrates import/export syntax.
// Run: qorejs examples/esm-demo.mjs
import { name, greet } from "../tests/fixtures/esm_mod.mjs";

console.log("ES module loaded:", name);
console.log(greet("qorejs"));

// Use a Qt binding from inside an ES module.
var f = new QFile("/proc/sys/kernel/hostname");
f.open(QIODevice.ReadOnly);
console.log("Running on:", f.readAll().toString().trim());
f.close();

exit(0);
