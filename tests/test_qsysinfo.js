#!/usr/bin/env dosjs
var t = require("../lib/test");

t.run("singleton type", function () {
    t.equal(typeof QSysInfo, "object", "QSysInfo is object, not function");
});

t.run("machine identity", function () {
    t.ok(typeof QSysInfo.machineHostName() === "string"
        && QSysInfo.machineHostName().length > 0, "machineHostName");
    t.ok(typeof QSysInfo.machineUniqueId() === "string"
        && QSysInfo.machineUniqueId().length > 0, "machineUniqueId");
    t.ok(typeof QSysInfo.bootUniqueId() === "string"
        && QSysInfo.bootUniqueId().length > 0, "bootUniqueId");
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
