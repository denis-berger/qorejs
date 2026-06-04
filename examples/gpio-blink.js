#!/usr/bin/env qorejs
// Blink an LED on GPIO line 17 (BCM) five times then exit.
// Requires a GPIO chip at /dev/gpiochip0 — skips on dev machines.
//
// Usage: qorejs examples/gpio-blink.js

var chipPath = "/dev/gpiochip0";
var lineOffset = 17;
var blinkMs = 200;
var count = 5;

var fi = new QFileInfo(chipPath);
if (!fi.exists()) {
    console.log("No " + chipPath + " — skipping on this machine");
    exit(0);
}

var chip = new GpioChip(chipPath);
if (!chip.isOpen()) {
    console.error("Failed to open", chipPath);
    exit(1);
}

console.log("Chip:", chip.name(), "(" + chip.numLines() + " lines)");

var led = chip.requestOutput(lineOffset, 0);
if (!led) {
    console.error("Failed to request line", lineOffset);
    chip.close();
    exit(1);
}

var blinks = 0;
var on = false;

var interval = setInterval(function () {
    on = !on;
    led.setValue(on ? 1 : 0);
    if (!on) {
        blinks++;
        console.log("Blink", blinks + "/" + count);
        if (blinks >= count) {
            clearInterval(interval);
            led.release();
            chip.close();
            exit(0);
        }
    }
}, blinkMs);
