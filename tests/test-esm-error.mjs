// Verify that importModule throws on unresolvable paths.
var threw = false;
try {
    importModule("./does-not-exist.mjs");
} catch (e) {
    threw = true;
    if (e.message.indexOf("cannot resolve") < 0) {
        console.error("FAIL: error message: " + e.message);
        exit(1);
    }
}
if (!threw) { console.error("FAIL: expected throw"); exit(1); }

console.log("esm error: OK");
exit(0);
