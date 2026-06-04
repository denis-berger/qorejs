#!/usr/bin/env qorejs
// Watch a GPIO input line for rising/falling edge events and print each one.
// Press Ctrl+C or send SIGTERM to exit cleanly.
//
// Usage: qorejs examples/gpio-watch.js [chip] [offset]
//   chip:   device path or index, default /dev/gpiochip0
//   offset: line offset, default 4

var chipArg  = argv[0] || "/dev/gpiochip0";
var offsetArg = parseInt(argv[1] || "4", 10);

var chipPath = /^\d+$/.test(chipArg)
    ? "/dev/gpiochip" + chipArg
    : chipArg;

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

console.log("Watching", chip.name(), "line", offsetArg, "— Ctrl+C to stop");

var line = chip.requestInput(offsetArg);
if (!line) {
    console.error("Failed to request line", offsetArg);
    chip.close();
    exit(1);
}

line.edgeEvent.connect(function (type, offset) {
    var edge = type === GpioLine.RisingEdge ? "RISING" : "FALLING";
    console.log(Qt.formatDateTime(new Date(), "hh:mm:ss.zzz"),
                "line", offset, edge);
});

onSignal("SIGTERM", function () { line.release(); chip.close(); exit(0); });
onSignal("SIGINT",  function () { line.release(); chip.close(); exit(0); });
