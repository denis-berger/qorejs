#!/usr/bin/env qorejs
// Countdown using setInterval + clearInterval + setTimeout chained quit.
// Demonstrates async lifecycle + auto-quit interaction.
let n = parseInt(argv[1] || "3", 10);

const tick = setInterval(() => {
    console.log(n);
    if (n-- === 0) {
        clearInterval(tick);
        setTimeout(() => { console.log("liftoff"); exit(0); }, 200);
    }
}, 500);
