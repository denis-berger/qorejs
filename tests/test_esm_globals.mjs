// Verify that engine globals are accessible from ES modules.
if (typeof console !== "object") { console.error("FAIL: console"); exit(1); }
if (typeof Qt !== "object")     { console.error("FAIL: Qt");     exit(1); }
if (typeof exit !== "function") { console.error("FAIL: exit");   exit(1); }
if (typeof QFile !== "function") { console.error("FAIL: QFile"); exit(1); }
if (typeof QProcess !== "function") { console.error("FAIL: QProcess"); exit(1); }
if (typeof require !== "function")  { console.error("FAIL: require");  exit(1); }
if (typeof importModule !== "function") { console.error("FAIL: importModule"); exit(1); }

// Verify we can actually use a binding.
var f = new QFile("/proc/version");
f.open(QIODevice.ReadOnly);
var content = f.readAll().toString();
f.close();
if (content.length === 0) { console.error("FAIL: QFile read"); exit(1); }

console.log("esm globals: OK");
exit(0);
