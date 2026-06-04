#!/usr/bin/env qorejs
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

// split — JS Array.split semantics: empty leading/trailing segments are
// emitted, so "foo@bar baz@qux" split on the email regex yields ["", " ", ""].
var sp = re.split("foo@bar baz@qux");
assert(sp.length === 3, "split length: " + sp.length);
assert(sp[0] === "" && sp[1] === " " && sp[2] === "",
       "split content: " + JSON.stringify(sp));

// split on empty subject — matches JS: returns [""].
var spE = re.split("");
assert(spE.length === 1 && spE[0] === "", "split empty: " + JSON.stringify(spE));

// split with a single trailing separator.
var spT = new QRegularExpression(",").split("a,b,");
assert(spT.length === 3 && spT[0] === "a" && spT[1] === "b" && spT[2] === "",
       "split trailing: " + JSON.stringify(spT));

// Invalid pattern
var bad = new QRegularExpression("(unclosed");
assert(!bad.isValid(), "invalid regex");
assert(bad.errorString().length > 0, "has error");

// Pattern options exposed and usable through the 2-arg constructor.
var ci = new QRegularExpression("hello", QRegularExpression.CaseInsensitiveOption);
assert(ci.match("HELLO"),     "CaseInsensitiveOption ctor matches HELLO");
assert(ci.match("hello"),     "CaseInsensitiveOption ctor matches hello");
assert(ci.patternOptions() === QRegularExpression.CaseInsensitiveOption,
       "patternOptions() round-trip");

// setPatternOptions mutates an existing regex.
var sp2 = new QRegularExpression("foo");
assert(!sp2.match("FOO"),     "case-sensitive default");
sp2.setPatternOptions(QRegularExpression.CaseInsensitiveOption);
assert(sp2.match("FOO"),      "setPatternOptions: now matches FOO");

console.log("PASS: qregularexpression");
exit(0);
