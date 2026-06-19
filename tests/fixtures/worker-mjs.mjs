// Worker script written as an ES module. Verifies that the worker can
// load .mjs files and that postMessage/onmessage globals are visible
// inside module scope.
onmessage = function (args) {
    postMessage({ doubled: args[0].value * 2 });
};
