#!/usr/bin/env qorejs
let n = 0;
const h = setInterval(() => {
    n++;
    if (n === 3) {
        clearInterval(h);

        // clearTimeout: cancel before fire — callback must not run.
        let fired = false;
        const ct = setTimeout(() => { fired = true; }, 30);
        clearTimeout(ct);

        // 60 ms > 30 ms so ct would have fired if not cleared.
        setTimeout(() => {
            if (n !== 3) { console.error("FAIL: n =", n); exit(1); }
            if (fired)   { console.error("FAIL: clearTimeout did not prevent fire"); exit(1); }
            console.log("OK: timers");
            exit(0);
        }, 60);
    }
}, 10);
