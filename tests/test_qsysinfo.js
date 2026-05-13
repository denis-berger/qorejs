#!/usr/bin/env dosjs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// All methods should return non-empty strings on Linux
assert(typeof QSysInfo.machineHostName() === "string"
    && QSysInfo.machineHostName().length > 0, "machineHostName");

assert(typeof QSysInfo.kernelVersion() === "string"
    && QSysInfo.kernelVersion().length > 0, "kernelVersion");

assert(QSysInfo.kernelType() === "linux", "kernelType");

assert(typeof QSysInfo.productType() === "string"
    && QSysInfo.productType().length > 0, "productType");

assert(typeof QSysInfo.productVersion() === "string"
    && QSysInfo.productVersion().length > 0, "productVersion");

assert(typeof QSysInfo.prettyProductName() === "string"
    && QSysInfo.prettyProductName().length > 0, "prettyProductName");

assert(QSysInfo.currentCpuArchitecture() === "x86_64"
    || QSysInfo.currentCpuArchitecture() === "aarch64"
    || QSysInfo.currentCpuArchitecture() === "arm", "currentCpuArchitecture");

assert(typeof QSysInfo.buildAbi() === "string"
    && QSysInfo.buildAbi().length > 0, "buildAbi");

assert(typeof QSysInfo.machineUniqueId() === "string"
    && QSysInfo.machineUniqueId().length > 0, "machineUniqueId");

assert(typeof QSysInfo.bootUniqueId() === "string"
    && QSysInfo.bootUniqueId().length > 0, "bootUniqueId");

// Verify it's a singleton object, not a constructor
assert(typeof QSysInfo === "object", "QSysInfo is object, not function");

console.log("PASS: qsysinfo");
exit(0);
