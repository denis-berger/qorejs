#!/usr/bin/env qorejs
// Timestamp and date arithmetic — log file naming, scheduling, etc.
// Showcases: QDateTime construction, format, epoch conversion, addDays/addMonths.
//
//   qorejs examples/timestamp.js
var now = new QDateTime();
now.setSecsSinceEpoch(Math.floor(Date.now() / 1000));

console.log("ISO:    ", now.toString());
console.log("date:   ", now.format("yyyy-MM-dd"));
console.log("time:   ", now.format("hh:mm:ss"));
console.log("epoch:  ", now.toSecsSinceEpoch());
console.log("custom: ", now.format("yyyyMMdd-hhmmss"));

// Date arithmetic
var deadline = new QDateTime();
deadline.setSecsSinceEpoch(now.toSecsSinceEpoch());
deadline.addDays(7);
console.log("+7d:    ", deadline.format("yyyy-MM-dd"));

deadline.addMonths(1);
console.log("+1m:    ", deadline.format("yyyy-MM-dd"));

// Parse a log timestamp
var log = new QDateTime("2025-06-15T08:30:00");
console.log("log:    ", log.format("dddd, MMMM d, yyyy"), "at", log.format("HH:mm"));

exit(0);
