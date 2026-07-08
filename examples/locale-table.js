#!/usr/bin/env qorejs
// Format the same value across locales — number, date, currency.
// Showcases: QLocale (Tier-2 #9) — formatNumber / toCurrencyString /
//            formatDateTime + identity/symbol accessors.
//
//   qorejs examples/locale-table.js

var now = Date.now();
var num = 1234567.891;
// formatNumber(double) uses 'g'/6 by default, which goes scientific past 6
// sig figs — pass an explicit precision so the value renders in full.
var NUM_PREC = 10;

// A spread across conventions: Western, German, French, Japanese, POSIX.
var locales = ["en_US", "de_DE", "fr_FR", "ja_JP", "ar_SA", "C"];

function pad(s, n) { s = String(s); while (s.length < n) s += " "; return s; }

console.log(pad("locale", 8) + pad("number", 16) + pad("currency", 18) + "date");
console.log(Array(58).join("-"));
for (var i = 0; i < locales.length; ++i) {
    var loc = new QLocale(locales[i]);
    console.log(
        pad(loc.name(), 8) +
        pad(loc.formatNumber(num, NUM_PREC), 16) +
        pad(loc.toCurrencyString(num), 18) +
        loc.formatDateTime(now, "yyyy-MM-dd HH:mm")
    );
}

console.log("");
console.log("de_DE decimalPoint='" + new QLocale("de_DE").decimalPoint() +
            "' groupSeparator='" + new QLocale("de_DE").groupSeparator() + "'");
exit(0);
