// Round-trip a variety of JSON-compatible payloads through a worker.
var cases = [
    { name: "null",    payload: null },
    { name: "bool",    payload: true },
    { name: "number",  payload: 3.14 },
    { name: "string",  payload: "hello" },
    { name: "array",   payload: [1, 2, 3] },
    { name: "object",  payload: { a: 1, b: { c: [true, "x"] } } }
];

var idx = 0;
var w = new Worker("fixtures/worker-echo-payload.js");

w.onmessage = function (args) {
    var got = args[0];
    var expected = cases[idx].payload;
    if (JSON.stringify(got) !== JSON.stringify(expected)) {
        console.error("FAIL: " + cases[idx].name +
                      " got=" + JSON.stringify(got) +
                      " want=" + JSON.stringify(expected));
        exit(1);
    }
    idx++;
    if (idx >= cases.length) {
        console.log("worker json types: OK");
        w.terminate();
        exit(0);
        return;
    }
    w.postMessage(cases[idx].payload);
};

w.postMessage(cases[0].payload);

setTimeout(function () {
    console.error("FAIL: json types timeout at idx=" + idx);
    exit(1);
}, 5000);
