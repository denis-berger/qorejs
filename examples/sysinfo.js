#!/usr/bin/env qorejs
// Print system identity — useful at the top of deployment/setup scripts.
// Showcases: QSysInfo full surface.
console.log("host:       ", QSysInfo.machineHostName());
console.log("kernel:     ", QSysInfo.kernelType(), QSysInfo.kernelVersion());
console.log("arch:       ", QSysInfo.currentCpuArchitecture());
console.log("product:    ", QSysInfo.prettyProductName());
console.log("type:       ", QSysInfo.productType(), QSysInfo.productVersion());
console.log("build abi:  ", QSysInfo.buildAbi());
console.log("machine id: ", QSysInfo.machineUniqueId().toString());
console.log("boot id:    ", QSysInfo.bootUniqueId().toString());
exit(0);
