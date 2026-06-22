#!/usr/bin/env qorejs
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');
// Fetch a URL via HTTP GET and print the response body.
// Usage: qorejs examples/http-get.js <url>

var url = argv[1];
if (!url) {
    console.error("Usage: qorejs examples/http-get.js <url>");
    exit(1);
}

var nam = new QNetworkAccessManager();
var req = new QNetworkRequest(url);

// Set a User-Agent header.
req.setHeader(QNetworkRequest.UserAgentHeader, "qorejs/0.2");

var reply = nam.get(req);

reply.errorOccurred.connect(function () {
    console.error("HTTP error:", reply.errorString());
    exit(1);
});

reply.finished.connect(function () {
    console.log("status:", reply.statusCode());
    console.log(reply.readAll().toString());
    exit(0);
});

setTimeout(function () {
    console.error("timeout");
    exit(1);
}, 15000);
