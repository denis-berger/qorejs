// A QML JavaScript resource library, imported by a .qml document via
//     import "lib/qml-helpers.js" as H
//
// `.pragma library` makes this a shared, stateless library (one instance across
// all importers, no access to the importing component's scope) — the standard
// way to factor pure helpers out of QML. See examples/qml-import-js.qml.
.pragma library

function greeting(name) {
    return "hello, " + name + " (from qml-helpers.js)";
}

function formatBytes(n) {
    var units = ["B", "KiB", "MiB", "GiB", "TiB"];
    var i = 0;
    while (n >= 1024 && i < units.length - 1) {
        n /= 1024;
        ++i;
    }
    return (i === 0 ? n : n.toFixed(1)) + " " + units[i];
}
