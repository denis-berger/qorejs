#!/usr/bin/env qorejs
// QSerialPort demo (roadmap #15). Lists the serial ports on the system, then —
// if `socat` is available — spins up a virtual loopback PTY pair and round-trips
// a line of bytes through it, exercising open/write/readyRead/close.
//
// On a real target, replace the loopback with an actual device:
//   var port = new QSerialPort("ttyAMA0");
//   port.setBaudRate(QSerialPort.Baud115200);
//   port.open(QSerialPort.ReadWrite);

const { QSerialPort, QSerialPortInfo } = require("qore:serial");

console.log("Available serial ports:");
for (const p of QSerialPortInfo.availablePorts())
    console.log("  " + p.portName + "  (" + p.systemLocation + ")  " +
                (p.description || "no description"));

const linkA = "/tmp/qorejs-serial-demo-a-" + Sys.pid;
const linkB = "/tmp/qorejs-serial-demo-b-" + Sys.pid;

const socat = new QProcess();
socat.start("/usr/bin/socat", [
    "pty,raw,echo=0,link=" + linkA,
    "pty,raw,echo=0,link=" + linkB,
]);
if (!socat.waitForStarted(2000)) {
    console.log("\n(socat unavailable — skipping the loopback demo)");
    exit(0);
}

// Wait for socat to publish both PTY symlinks, then open the pair.
function whenReady(cb) {
    let tries = 0;
    const t = setInterval(function () {
        if (new QFileInfo(linkA).exists() && new QFileInfo(linkB).exists()) {
            clearInterval(t);
            cb();
        } else if (++tries > 30) {
            clearInterval(t);
            console.error("PTYs never appeared");
            socat.terminate();
            exit(1);
        }
    }, 50);
}

whenReady(function () {
    const writer = new QSerialPort(linkA);
    const reader = new QSerialPort(linkB);
    for (const port of [writer, reader]) {
        port.setBaudRate(QSerialPort.Baud115200);
        if (!port.open(QSerialPort.ReadWrite)) {
            console.error("open failed: " + port.errorString());
            socat.terminate();
            exit(1);
        }
    }

    reader.readyRead.connect(function () {
        const got = reader.readAll().toString();
        console.log("\nloopback received: " + JSON.stringify(got));
        writer.close();
        reader.close();
        socat.terminate();
        socat.waitForFinished(1000);
        exit(0);
    });

    writer.write("hello serial\n");
});

setTimeout(function () {
    console.error("timed out");
    socat.terminate();
    exit(1);
}, 5000);
