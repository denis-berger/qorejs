#!/usr/bin/env dosjs
let n = 0;
const h = setInterval(() => {
    n++;
    if (n === 3) {
        clearInterval(h);
        setTimeout(() => {
            if (n !== 3) { console.error("FAIL: n =", n); exit(1); }
            console.log("OK: timers");
            exit(0);
        }, 20);
    }
}, 10);
