#!/usr/bin/env qorejs
// GPIO test — skips gracefully when no gpiochip hardware is present.
// On embedded targets with real GPIO, this tests open/close and line request.

var t = require("../lib/test");

var chipPath = "/dev/gpiochip0";
var fi = new QFileInfo(chipPath);
var hasHardware = fi.exists();

if (!hasHardware) {
    console.log("SKIP: " + chipPath + " not present — chip-open tests skipped");
}

t.run("GpioLine — enums present", function () {
    t.equal(GpioLine.RisingEdge,  1, "RisingEdge == 1");
    t.equal(GpioLine.FallingEdge, 2, "FallingEdge == 2");
});

t.run("GpioChip — invalid path returns closed chip", function () {
    var bad = new GpioChip("/dev/gpiochip_does_not_exist");
    t.ok(!bad.isOpen(), "invalid path → isOpen() false");
});

if (hasHardware) {
    var chip;

    t.run("GpioChip — open by path", function () {
        chip = new GpioChip(chipPath);
        t.ok(chip.isOpen(), "chip is open");
        t.ok(chip.name().length > 0, "chip has a name: " + chip.name());
        t.ok(chip.numLines() > 0, "chip has lines: " + chip.numLines());
    });

    t.run("GpioChip — open by index", function () {
        var chip0 = new GpioChip(0);
        t.ok(chip0.isOpen(), "chip(0) is open");
        chip0.close();
        t.ok(!chip0.isOpen(), "chip(0) closed");
    });

    if (chip && chip.isOpen()) chip.close();
}

t.summary();
