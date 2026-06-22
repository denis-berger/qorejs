#!/usr/bin/env qorejs
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');
// POST a JSON body to a URL and print the response.
// Usage: qorejs examples/http-post.js <url> [json-body]

var url  = argv[1];
var body = argv[2] || '{"hello":"qorejs"}';

if (!url) {
    console.error("Usage: qorejs examples/http-post.js <url> [json-body]");
    exit(1);
}

var nam = new QNetworkAccessManager();
var req = new QNetworkRequest(url);
req.setHeader(QNetworkRequest.UserAgentHeader, "qorejs/0.2");
req.setRawHeader("Content-Type", "application/json");

var reply = nam.post(req, body);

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
