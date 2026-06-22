#!/usr/bin/env qorejs
// requires: network
// The `qore:<name>` require loader: a valid module returns a namespace of
// Q-prefixed constructors and installs NO globals; an unknown module throws.
var t = require("../lib/test");

t.run("require('qore:network') returns a namespace with QTcpSocket", function () {
    var net = require("qore:network");
    t.equal(typeof net, "object", "namespace is an object");
    t.ok(net.QTcpSocket !== undefined, "QTcpSocket present");
    var s = new net.QTcpSocket();
    t.equal(s.state(), net.QTcpSocket.UnconnectedState, "constructor + mirrored enum work");
});

t.run("require('qore:network') is cached (same namespace object)", function () {
    t.equal(require("qore:network"), require("qore:network"), "cached by name");
});

t.run("the loader installs no globals", function () {
    var g = (function () { return this; })();
    t.equal(g.QTcpSocket, undefined, "QTcpSocket is not a global");
});

t.run("an unknown binding module throws at the require site", function () {
    t.throws(function () { require("qore:bogus"); }, "unknown module throws");
});

t.summary();
