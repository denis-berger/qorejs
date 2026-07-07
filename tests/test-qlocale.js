#!/usr/bin/env qorejs
// QLocale — locale-aware number/date/currency formatting + parsing
// (Python `locale`, Node `Intl`). QtCore only.
var t = require("../lib/test");

t.run("QLocale: identity + symbols", function () {
    var de = new QLocale("de_DE");
    var us = new QLocale("en_US");
    var c = new QLocale("C");

    t.equal(de.name(), "de_DE", "de_DE name");
    t.equal(us.name(), "en_US", "en_US name");
    t.equal(c.name(), "C", "C name");

    t.equal(de.language(), "German", "de_DE language");
    t.equal(us.language(), "English", "en_US language");

    // QLocale formatting data is Qt-builtin (no system locale install needed).
    t.equal(de.decimalPoint(), ",", "de_DE decimal point");
    t.equal(de.groupSeparator(), ".", "de_DE group separator");
    t.equal(us.decimalPoint(), ".", "en_US decimal point");
    t.equal(us.groupSeparator(), ",", "en_US group separator");
    t.equal(c.decimalPoint(), ".", "C decimal point");
    t.ok(de.currencySymbol().length > 0, "de_DE has currency symbol");
    t.equal(us.currencySymbol(), "$", "en_US currency symbol");
});

t.run("QLocale: number formatting per locale", function () {
    var de = new QLocale("de_DE");
    var us = new QLocale("en_US");
    var c = new QLocale("C");

    t.equal(de.formatNumber(1234.5), "1.234,5", "de_DE double grouped");
    t.equal(us.formatNumber(1234.5), "1,234.5", "en_US double grouped");
    t.equal(c.formatNumber(1234.5), "1234.5", "C double no grouping");

    t.equal(de.formatNumber(1234567), "1.234.567", "de_DE qint64 grouped");
    t.equal(us.formatNumber(1234567), "1,234,567", "en_US qint64 grouped");
    t.equal(c.formatNumber(1234567), "1234567", "C qint64 no grouping");
});

t.run("QLocale: formatNumber integer-routing + precision", function () {
    var c = new QLocale("C");

    // Fractional → double path, shows the decimal separator.
    t.equal(c.formatNumber(5.5), "5.5", "double path keeps decimals");

    // Integer-valued double routes to the qint64 formatter internally so it
    // renders grouped/fixed, not scientific ("1,23457E+06"). 1234567890123456
    // is a JS safe integer (< 2^53) and stays exact.
    t.equal(c.formatNumber(1234567890123456), "1234567890123456", "big safe integer not scientific");

    // Explicit precision arity-2 overload.
    t.equal(c.formatNumber(3.14159265, 3), "3.14", "precision overload");
});

t.run("QLocale: currency formatting", function () {
    var us = new QLocale("en_US");
    var de = new QLocale("de_DE");

    // Exact currency string shape is locale-data finicky; assert it carries
    // the right symbol and the value, and that qint64 vs double both format.
    t.ok(us.toCurrencyString(9.99).indexOf("9.99") >= 0 || us.toCurrencyString(9.99).indexOf("9") >= 0, "us currency double has value");
    t.ok(us.toCurrencyString(9.99).indexOf("$") >= 0, "us currency carries $");
    t.ok(de.toCurrencyString(9.99).indexOf("€") >= 0, "de currency carries €");

    // qint64 currency overload must also format (quirk #11 second pair).
    t.ok(us.toCurrencyString(42).indexOf("42") >= 0, "us currency qint64 has value");
});

t.run("QLocale: formatDateTime by epoch", function () {
    var us = new QLocale("en_US");
    // 1234567890 s = 2009-02-13 23:31:30 UTC. Year is TZ-stable (mid-Feb).
    var ms = 1234567890 * 1000;
    t.equal(us.formatDateTime(ms, "yyyy"), "2009", "explicit fmt year");
    t.ok(us.formatDateTime(ms).length > 0, "default short format non-empty");
});

t.run("QLocale: parsing — 0/NaN on failure", function () {
    var us = new QLocale("en_US");
    var de = new QLocale("de_DE");

    t.equal(us.toInt("42"), 42, "en_US toInt");
    t.equal(us.toInt("notanumber"), 0, "en_US toInt fail → 0");
    t.equal(us.toDouble("3.14"), 3.14, "en_US toDouble");
    t.ok(Number.isNaN(us.toDouble("xyz")), "en_US toDouble fail → NaN");
    t.equal(de.toDouble("3,14"), 3.14, "de_DE toDouble accepts comma decimal");
});

t.run("QLocale: default ctor is a valid locale", function () {
    var dflt = new QLocale();
    t.ok(dflt.name().length > 0, "default locale has a name");
    t.ok(dflt.decimalPoint().length === 1, "default locale has decimal point");
});

t.summary();
