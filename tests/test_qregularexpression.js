#!/usr/bin/env dosjs
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var re = new QRegularExpression("(\\w+)@(\\w+)");

// isValid
assert(re.isValid(), "valid");
assert(re.pattern() === "(\\w+)@(\\w+)", "pattern");

// match
assert(re.match("foo@bar"), "match true");
assert(!re.match("hello world"), "match false");

// capture
var c = re.capture("foo@bar");
assert(c.length === 3, "capture length");
assert(c[0] === "foo@bar", "capture 0");
assert(c[1] === "foo", "capture 1");
assert(c[2] === "bar", "capture 2");

// no match capture
var c2 = re.capture("no match");
assert(c2.length === 0, "no match empty");

// allCaptures
var all = re.allCaptures("foo@bar and baz@qux");
assert(all.length === 2, "allCaptures length");
assert(all[0] === "foo@bar", "allCaptures 0");
assert(all[1] === "baz@qux", "allCaptures 1");

// replace (Qt uses \1 \2 for backreferences)
var rep = re.replace("foo@bar", "\\2.\\1");
assert(rep === "bar.foo", "replace");

// split — returns text between matches
var sp = re.split("foo@bar baz@qux");
assert(sp.length === 1 && sp[0] === " ", "split between matches");

// Invalid pattern
var bad = new QRegularExpression("(unclosed");
assert(!bad.isValid(), "invalid regex");
assert(bad.errorString().length > 0, "has error");

// Enum
assert(typeof QRegularExpression.CaseInsensitiveOption === "number", "CaseInsensitive enum");

console.log("PASS: qregularexpression");
exit(0);
