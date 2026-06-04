#!/usr/bin/env qorejs
// Parse and dissect URLs — useful for validating config files, log parsing.
// Showcases: QUrl decomposition, mutation, local file detection.
//
//   qorejs examples/url-parse.js https://user:pass@api.example.com:8443/v2/endpoint?key=val#section
if (argv.length < 2) {
    console.error("usage: qorejs examples/url-parse.js <url>");
    exit(1);
}
var u = new QUrl(argv[1]);

if (!u.isValid()) {
    console.error("invalid URL:", u.errorString());
    exit(1);
}

console.log("scheme:   ", u.scheme());
console.log("host:     ", u.host());
console.log("port:     ", u.port());
console.log("path:     ", u.path());
console.log("query:    ", u.query());
console.log("fragment: ", u.fragment());
console.log("user:     ", u.userName());
console.log("password: ", u.password());
console.log("fileName: ", u.fileName());
console.log("authority:", u.authority());
console.log("relative: ", u.isRelative());
console.log("localFile:", u.isLocalFile());
if (u.isLocalFile()) console.log("localPath:", u.toLocalFile());
exit(0);
