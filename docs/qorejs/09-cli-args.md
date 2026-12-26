# CLI arguments

qorejs exposes Qt's `QCommandLineParser` and `QCommandLineOption` for argument
parsing, with one qorejs addition: a `process()` method that handles `--help` /
`--version` and parse errors for you, terminating immediately.

These are JS globals (`QCommandLineParser`, `QCommandLineOption`) and work in
QML too (where `argv` also resolves).

## Defining options

```js
const parser = new QCommandLineParser()
parser.setApplicationDescription("Resize images")
parser.addHelpOption()                       // adds --help / -h
parser.addVersionOption()                    // adds --version / -v

const out = new QCommandLineOption(["o", "output"], "output file", "FILE")
const quiet = new QCommandLineOption(["q", "quiet"], "suppress output")
parser.addOption(out)
parser.addOption(quiet)
parser.addPositionalArgument("files", "input images", "<file...>")
```

`QCommandLineOption` constructors:

| Form | |
|------|---|
| `new QCommandLineOption(name)` / `([names])` | without a description in the help |
| `new QCommandLineOption(name, description)` | single name (long) |
| `new QCommandLineOption([names], description)` | long + short (`["output", "o"]`) |
| `new QCommandLineOption([names], description, valueName)` | takes a value (`--output FILE`) |
| `new QCommandLineOption([names], description, valueName, defaultValue)` | …with a default |

(`addOption` takes the option *object* — wrappers can't be passed as typed C++
references, so it accepts the object and unwraps it.)

## Parsing

| Method | |
|--------|---|
| `parser.parse(args)` | parse without exiting; `false` on error (read `errorText()`) |
| `parser.process(args)` / `parser.process()` | parse + auto-help (see below) |
| `parser.isSet(name)` | was the option given? |
| `parser.value(name)` / `parser.values(name)` | its value(s) |
| `parser.positionalArguments()` | the non-option args |
| `parser.errorText()` / `parser.helpText()` | last error / full help text |

`process()` with no argument takes `argv`, whose first entry is the script and does
not count.

## `process()` is terminal

`process()` is auto-help:

- `--help` (if `addHelpOption()` was called) → prints help to **stdout**,
  exits 0.
- `--version` (if `addVersionOption()`) → prints the version to **stdout**,
  exits 0.
- a parse error → prints the error + help to **stderr**, exits 1.

And it's **terminal in JS mode**: code after a triggered `process()` does **not**
run. Unlike the [`exit()`](03-globals.md) global — which is *deferred*, so later
code in the same block still executes — `process()` throws a hard-exit sentinel
that unwinds the rest of the script at once. `main()` returns the carried code
without entering the event loop. In a timer, a signal handler, a promise or a QML
handler it ends that callback, and the script right after it. (In the REPL the
session goes on.)

```js
const parser = new QCommandLineParser()
parser.addHelpOption()
parser.addVersionOption()
parser.process(argv)            // --help / --version / parse error exit here
// only reached on a clean parse:
const files = parser.positionalArguments()
```

This is why `--help` prints help and stops, rather than printing help *and* then
running the script body.

## Notes

- See also: `tests/test-command-line-parser.js` for usage patterns.
