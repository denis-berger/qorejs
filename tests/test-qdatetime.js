#!/usr/bin/env qorejs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Construct from ISO string
var d = new QDateTime("2025-06-15T12:30:00");
assert(d.isValid(), "valid");
assert(d.year() === 2025, "year");
assert(d.month() === 6, "month");
assert(d.day() === 15, "day");
assert(d.hour() === 12, "hour");
assert(d.minute() === 30, "minute");
assert(d.second() === 0, "second");

// toString with format
assert(d.format("yyyy-MM-dd") === "2025-06-15", "format");
assert(d.format("dd/MM/yyyy") === "15/06/2025", "format2");

// ISO toString (default)
assert(d.toString() === "2025-06-15T12:30:00", "toString ISO");

// Epoch round-trip
var epoch = d.toSecsSinceEpoch();
assert(epoch > 0, "epoch positive");
var d2 = new QDateTime();
d2.setSecsSinceEpoch(epoch);
assert(d2.format("yyyy-MM-dd") === "2025-06-15", "epoch round-trip");

// Millisecond precision
var ms = d.toMSecsSinceEpoch();
assert(ms === epoch * 1000, "msecs");

// addDays
d.addDays(1);
assert(d.day() === 16, "addDays");
d.addDays(-1);
assert(d.day() === 15, "addDays negative");

// addMonths
d.addMonths(1);
assert(d.month() === 7, "addMonths");
assert(d.day() === 15, "addMonths day preserved");

// secsTo: a QDateTime as in Qt, or seconds since 1970. An object used to count as 0
// (plans/030-global-review.md, R14-6).
var a = new QDateTime("2026-01-01T00:00:00Z"), b = new QDateTime("2026-01-01T00:01:30Z");
assert(a.secsTo(b) === 90 && b.secsTo(a) === -90, "secsTo a QDateTime");
assert(a.secsTo(b.toSecsSinceEpoch()) === 90, "secsTo a number");
[undefined, null, {}, "2026-01-01", new QUrl("a:b")].forEach(function (other) {
    var thrown = null;
    try { a.secsTo(other); } catch (e) { thrown = e; }
    assert(thrown instanceof TypeError, "secsTo " + other + ": " + thrown);
});

// Empty / invalid
var empty = new QDateTime();
assert(!empty.isValid(), "empty invalid");

var bad = new QDateTime("not a date");
assert(!bad.isValid(), "bad string invalid");

console.log("PASS: qdatetime");
exit(0);
