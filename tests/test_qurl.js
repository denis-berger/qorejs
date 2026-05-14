#!/usr/bin/env dosjs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var u = new QUrl("https://user:pass@example.com:8080/path?q=1#frag");

assert(u.isValid(), "valid");
assert(u.scheme() === "https", "scheme");
assert(u.host() === "example.com", "host");
assert(u.port() === 8080, "port");
assert(u.path() === "/path", "path");
assert(u.query() === "q=1", "query");
assert(u.fragment() === "frag", "fragment");
assert(u.userName() === "user", "userName");
assert(u.password() === "pass", "password");
assert(u.fileName() === "path", "fileName");
assert(u.authority() === "user:pass@example.com:8080", "authority");
assert(!u.isRelative(), "not relative");
assert(!u.isLocalFile(), "not local file");
assert(!u.isEmpty(), "not empty");

// Mutations
u.setScheme("http");
assert(u.scheme() === "http", "setScheme");
u.setHost("other.com");
assert(u.host() === "other.com", "setHost");
u.setPort(9090);
assert(u.port() === 9090, "setPort");

// Empty / invalid
var e = new QUrl();
assert(e.isEmpty(), "empty");
assert(!e.isValid(), "empty not valid");

var bad = new QUrl("::not-valid");
assert(!bad.isValid(), "invalid url");
assert(bad.errorString().length > 0, "has error string");

// Local file
var f = new QUrl("file:///tmp/test.txt");
assert(f.isLocalFile(), "isLocalFile");
assert(f.toLocalFile() === "/tmp/test.txt", "toLocalFile");
assert(f.scheme() === "file", "file scheme");

// Enum access
assert(typeof QUrl.TolerantMode === "number", "TolerantMode enum");
assert(typeof QUrl.RemoveScheme === "number", "RemoveScheme enum");

console.log("PASS: qurl");
exit(0);
