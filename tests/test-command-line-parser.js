#!/usr/bin/env qorejs
// QCommandLineParser / QCommandLineOption — option & flag parsing, plus the
// non-exiting query API. The auto-exit behavior of process() (--help/--version
// → stdout + exit 0, parse error → stderr + exit 1) is covered by
// tests/test-command-line-parser.sh; the synchronous .js harness can't observe
// a deferred exit (CLAUDE.md quirk #7). Here we drive parse() directly and
// assert via isSet/value/positionalArguments/errorText/helpText.
var t = require("../lib/test");

t.run("flag: long + short names register and isSet", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption(["v", "verbose"], "verbose"));
    t.ok(p.parse(["prog", "--verbose"]), "parse --verbose");
    t.ok(p.isSet("verbose"), "isSet(long)");
    t.ok(p.isSet("v"), "isSet(short alias)");

    var p2 = new QCommandLineParser();
    p2.addOption(new QCommandLineOption(["v", "verbose"], "verbose"));
    t.ok(p2.parse(["prog", "-v"]), "parse -v");
    t.ok(p2.isSet("verbose"), "-v sets the long name");
});

t.run("single-name option via bare-string ctor", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption("verbose", "verbose"));
    t.ok(p.parse(["prog", "--verbose"]), "parse --verbose");
    t.ok(p.isSet("verbose"), "isSet");
});

t.run("option without a description, as in Qt", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption("quiet"));
    p.addOption(new QCommandLineOption(["f", "force"]));
    t.ok(p.parse(["prog", "--quiet", "-f"]), p.errorText());
    t.ok(p.isSet("quiet") && p.isSet("force"));
});

t.run("value option: explicit value + default", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption(["o", "output"], "output", "file", "out.bin"));
    t.ok(p.parse(["prog"]), "parse with no opts");
    t.equal(p.value("output"), "out.bin", "default value when absent");
    t.ok(p.parse(["prog", "--output", "x.txt"]), "parse --output x.txt");
    t.equal(p.value("output"), "x.txt", "explicit value");
    t.equal(p.value("o"), "x.txt", "value() resolves the short name too");
});

t.run("value option: 3-arg form (valueName, no default)", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption(["o", "output"], "output", "file"));
    t.ok(p.parse(["prog", "--output", "z"]), "parse --output z");
    t.equal(p.value("output"), "z", "value");
    t.ok(p.parse(["prog"]), "parse without it");
    t.equal(p.value("output"), "", "empty string when absent");
});

t.run("positional arguments", function () {
    var p = new QCommandLineParser();
    p.addPositionalArgument("src", "source");
    t.ok(p.parse(["prog", "a", "b", "c"]), "parse positionals");
    var pos = p.positionalArguments();
    t.equal(pos.length, 3, "count");
    t.equal(pos[0], "a", "[0]");
    t.equal(pos[2], "c", "[2]");
});

t.run("unknown option: parse returns false + errorText", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption(["v", "verbose"], "verbose"));
    t.equal(p.parse(["prog", "--nope"]), false, "parse returns false");
    t.ok(p.errorText().length > 0, "errorText is non-empty");
});

t.run("help option: isSet + helpText", function () {
    var p = new QCommandLineParser();
    p.setApplicationDescription("a tool");
    p.addHelpOption();
    t.ok(p.parse(["prog", "--help"]), "parse --help");
    t.ok(p.isSet("help"), "help isSet");
    t.ok(p.helpText().indexOf("Usage") >= 0, "helpText has Usage");
    t.ok(p.helpText().indexOf("a tool") >= 0, "helpText carries the description");
});

t.run("repeatable value option: values()", function () {
    var p = new QCommandLineParser();
    p.addOption(new QCommandLineOption(["x"], "x", "val"));
    t.ok(p.parse(["prog", "-x", "1", "-x", "2"]), "parse repeats");
    t.equal(p.values("x").length, 2, "values().length");
    t.equal(p.values("x")[1], "2", "values()[1]");
});

t.summary();
