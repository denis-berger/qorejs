#!/usr/bin/env qorejs
// requires: serial
// Test QSerialPort (roadmap #15): enumeration, mirrored enums, error handling,
// and a real async loopback round-trip over a socat virtual PTY pair.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

const { QSerialPort, QSerialPortInfo } = require("qore:serial");

// --- enumeration (always available, even with no real ports) -----------------
const ports = QSerialPortInfo.availablePorts();
assert(ports.length !== undefined, "availablePorts returns an array-like");
const names = QSerialPortInfo.availablePortNames();
assert(names.length === ports.length, "port names count matches");

// --- mirrored enums (V4 quirk #1) --------------------------------------------
assert(QSerialPort.Baud115200 === 115200, "Baud115200 enum value");
assert(QSerialPort.Data8 === 8, "Data8 enum value");
assert(QSerialPort.ReadWrite === 3, "ReadWrite OpenMode value");
assert(QSerialPort.NoParity === 0, "NoParity enum value");

// --- error handling on a bad port --------------------------------------------
const bad = new QSerialPort("definitely-not-a-real-port-xyz");
assert(bad.isOpen() === false, "new port is closed");
assert(bad.open(QSerialPort.ReadWrite) === false, "opening a bogus port fails");
assert(bad.error() !== QSerialPort.NoError, "error is set after failed open");

// --- async loopback over socat PTY pair --------------------------------------
const linkA = "/tmp/qorejs-serial-a-" + Sys.pid;
const linkB = "/tmp/qorejs-serial-b-" + Sys.pid;

const socat = new QProcess();
socat.start("/usr/bin/socat", [
    "pty,raw,echo=0,link=" + linkA,
    "pty,raw,echo=0,link=" + linkB,
]);
assert(socat.waitForStarted(3000), "socat started");

let tries = 0;
const wait = setInterval(function () {
    if (new QFileInfo(linkA).exists() && new QFileInfo(linkB).exists()) {
        clearInterval(wait);
        runLoopback();
    } else if (++tries > 40) {
        clearInterval(wait);
        console.error("FAIL: PTYs never appeared");
        socat.terminate();
        exit(1);
    }
}, 50);

function runLoopback() {
    const writer = new QSerialPort(linkA);
    const reader = new QSerialPort(linkB);
    [writer, reader].forEach(function (port) {
        port.setBaudRate(QSerialPort.Baud115200);
        assert(port.open(QSerialPort.ReadWrite), "open " + port.portName() + ": " + port.errorString());
        assert(port.isOpen(), "port reports open");
    });

    reader.readyRead.connect(function () {
        const got = reader.readAll().toString();
        assert(got === "ping\n", "loopback data: got '" + got + "'");
        writer.close();
        reader.close();
        assert(!writer.isOpen(), "writer closed");
        socat.terminate();
        socat.waitForFinished(2000);
        exit(0);
    });

    writer.write("ping\n");
}

setTimeout(function () {
    console.error("FAIL: test timed out");
    socat.terminate();
    exit(1);
}, 6000);
