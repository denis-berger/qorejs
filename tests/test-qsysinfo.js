#!/usr/bin/env qorejs
var t = require("../lib/test");

t.run("singleton type", function () {
    t.equal(typeof QSysInfo, "object", "QSysInfo is object, not function");
});

t.run("machine identity", function () {
    t.ok(typeof QSysInfo.machineHostName() === "string"
        && QSysInfo.machineHostName().length > 0, "machineHostName");
    // machineUniqueId/bootUniqueId return QByteArray → JS ArrayBuffer
    // (same contract as QFile::readAll). Use .toString() for the text view.
    var mid = QSysInfo.machineUniqueId();
    t.ok(mid.constructor.name === "ArrayBuffer", "machineUniqueId is ArrayBuffer");
    t.ok(mid.toString().length > 0, "machineUniqueId non-empty");
    var bid = QSysInfo.bootUniqueId();
    t.ok(bid.constructor.name === "ArrayBuffer", "bootUniqueId is ArrayBuffer");
    t.ok(bid.toString().length > 0, "bootUniqueId non-empty");
});

t.run("kernel info", function () {
    t.equal(QSysInfo.kernelType(), "linux", "kernelType");
    t.ok(typeof QSysInfo.kernelVersion() === "string"
        && QSysInfo.kernelVersion().length > 0, "kernelVersion");
});

t.run("product info", function () {
    t.ok(typeof QSysInfo.productType() === "string"
        && QSysInfo.productType().length > 0, "productType");
    t.ok(typeof QSysInfo.productVersion() === "string"
        && QSysInfo.productVersion().length > 0, "productVersion");
    t.ok(typeof QSysInfo.prettyProductName() === "string"
        && QSysInfo.prettyProductName().length > 0, "prettyProductName");
});

t.run("arch and abi", function () {
    var arch = QSysInfo.currentCpuArchitecture();
    t.ok(arch === "x86_64" || arch === "aarch64" || arch === "arm",
        "currentCpuArchitecture: " + arch);
    t.ok(typeof QSysInfo.buildAbi() === "string"
        && QSysInfo.buildAbi().length > 0, "buildAbi");
});

t.summary();
