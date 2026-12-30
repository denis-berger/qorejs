# Build, test & release

## Building

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/qorejs examples/hello.js
```

The build system is deliberately plain:

- **CMake ≥ 3.21**, C++20. The top-level [`CMakeLists.txt`](../../CMakeLists.txt)
  is thin — it `find_package`s Qt (Core+Qml always; the optional Qt modules only
  for enabled plugins), finds Yoga, and wires each `lib/`/`app/` subdir with
  `add_subdirectory` (libraries before the apps that consume them).
- **Sources are globbed** with `CONFIGURE_DEPENDS`, so adding a new wrapper header
  needs no CMake edit — just register it ([Adding a binding](02-adding-a-binding.md)).
- **`QOREJS_BUILD_*` options** (default ON) gate the optional plugins and whether
  their Qt module is even required — a lean image flips them OFF and ships only
  Core+Qml ([Plugins](03-plugins.md)). `QOREJS_BUILD_EXAMPLES` gates the C++
  embedding examples.
- **QML plugins install to `<prefix>/<libdir>/qt6/qml`** (relative, so
  `cmake --install --prefix X` is self-contained). qorejs adds `<exe-dir>/qml` and
  the standard `$QML_IMPORT_PATH` at runtime (`addHostImportPaths`) so an
  uninstalled build tree and a non-`/usr` prefix both resolve `Tui`/`Qore.*`
  without `LD_LIBRARY_PATH`.
- **Verify no QtQuick/GUI leaked in**: `ldd ./build/qorejs` — the binary must show
  only `Core`, `Qml`, the `Network` that Qt Qml needs itself, and `libqore-core.so`.

## Testing

The runner is [`tests/run-tests.sh`](../../tests/run-tests.sh):

```bash
tests/run-tests.sh                  # everything, up to 8 tests at a time
tests/run-tests.sh label serial     # the tests with one of these in their path
tests/run-tests.sh -v -j 1 test-qfile.js
QOREJS_BIN=/other/build/qorejs tests/run-tests.sh
```

Every `test-*.{js,mjs,qml,sh}` in `tests/` and `tests/tui/` has to **exit with 0** within
three minutes (`-t`). The output of a failed test is shown; at the end come the failed and
the skipped tests. A test that cannot run here prints a line that starts with `SKIP: ` and
the reason. Tests run at the same time, so none may count on a port, a file name in `/tmp`
or having the machine for itself. Without a UTF-8 locale the runner sets `LC_ALL=C.UTF-8`, as
Tui draws in ASCII otherwise.

Two directives in the first five lines, after `//` or `#`:

- `args: …` — extra argv for a script that is not a shell script.
- `requires: <name> …` — skip the test unless the named `Qore.<Name>` plugins
  were built (so a `QOREJS_BUILD_NETWORK=OFF` build doesn't fail network tests).
  A test that names `dbus` gets a session bus of its own, if there is `dbus-run-session`.

A shell test that types into a program sources `tests/helpers/pty.sh` and is written in Python
from there on. `Program` of `tests/helpers/terminal.py` starts qorejs on a terminal of its own:

```python
app = Program("fixtures/tui-shift-tab.qml")     # waits for READY; ready="..." for another text
app.send(TAB, TAB, b"\x1b[Z", ENTER)
app.finish("C:0;B:1")                           # exit code 0, and this in what it wrote
```

One that only looks at the output sources `tests/tui/script.sh`: with it `script -qc` fails the
test when the program does not exit with 0, a crash included.

The test framework is [`lib/test.js`](../../lib/test.js) — a minimal in-house
CommonJS module (`ok`/`equal`/`notEqual`/`deepEqual`/`throws`/`match`/`run`/
`summary`), **synchronous only**. No external framework.

### Test categories

| Where | What |
|-------|------|
| `tests/*.js` | JS-mode binding tests (QFile, QProcess, sockets, sql, workers, …). |
| `tests/*.mjs` | ESM-mode tests. |
| `tests/*.qml` | QML-mode tests (import-js, singletons, log inference, sync exit). |
| `tests/*.sh` | CLI/shell-driven (repl, cli parser, log, embed, shared-tracker). |
| `tests/tui/*.sh` | the bulk — TUI behaviour, driven against the headless/**buffer** TTY (`QOREJS_TTY=buffer`, no PTY needed — [TUI internals](05-tui-internals.md#headless-testing)). |
| `tests/fixtures/`, `tests/tui/fixtures/` | worker scripts, ESM modules, QML fixtures. |
| `tests/helpers/` | what stands in for the other side: terminal, D-Bus services, BLE peers (Python and C). |

The examples are tested too: `tests/test-examples.js` (scripts that end by themselves),
`test-examples-peers.sh` (those that need a server or a signal), `test-examples-qml.js`
(every QML one, headless). `tests/test-docs.js` checks the links in the docs and that
`examples/README.md` has every example.

The QoreLog library has QtTest suites of its own, `lib/log/tests/check-standalone.sh`.

`.github/workflows/ci.yml` runs all of this for every push to `master`, and the suite again
on a build without plugins. `homebrew.yml` runs the suite on the newest Qt, the one of
Homebrew, once a week (`packaging/ci-homebrew.sh`).

## Conventions recap

- **C++**: 4-space indent, Qt naming (`camelCaseMethods`, `m_`), no exceptions
  (surface via `engine.throwError`/rejected promises).
- **QML imports carry no version — ever.** `import Tui`, not `import Tui 1.0`
  (Qt 6.5+ auto-resolves latest). Remove any stray version in the same commit.
- **In QML use `Qt.exit(code)`**, not the qorejs `exit()` global — the `Tui`/`Qore`
  modules must run under `qoreml`, which defines no JS globals.
- **Docs**: user-facing in `docs/qorejs/`, `docs/tui/`, `docs/wui/`; contributor-facing here
  in `docs/internals/`; `plans/` for design notes, numbered `NNN-<name>.md`
  in creation order (`plans/done/` when executed, same number);
  `CLAUDE.md` is the roadmap/architecture record.

## Releasing

The binary version has a **single source of truth**: the top-level
[`CMakeLists.txt`](../../CMakeLists.txt) `project(... VERSION x.y.z)`, injected as
`QOREJS_VERSION`/`QOREML_VERSION`. **Never hardcode a version string.** Checklist:

1. Bump the CMake `VERSION`.
2. Update `buildroot/package/qorejs/qorejs.mk` `QOREJS_VERSION` (manual —
   Buildroot can't read CMake).
3. `gh workflow run homebrew.yml`: does the suite pass on the newest Qt?
   Then `git tag vX.Y <commit>` (lightweight).
4. Push the tag; `.github/workflows/release.yml` builds the `.deb`s into a draft
   release. Try them on a 32-bit and a 64-bit Pi, then publish it
   ([Debian packages](../qorejs/12-buildroot.md#debian-packages)).

Buildroot packaging lives in `buildroot/`, an external tree with `qorejs` and the packages
Buildroot lacks (`BR2_PACKAGE_QOREJS_*` mirror the `QOREJS_BUILD_*` gates). See
[`docs/qorejs/12-buildroot.md`](../qorejs/12-buildroot.md).

### Commit conventions

- **Commit on the current branch** — no branch-before-commit reflex — but **always
  ask before committing** (finishing a feature is not an implicit commit request).
- **No trailers** in commits and PR bodies (`Co-Authored-By`, `Claude-Session` or any other).

## See also

- [`CMakeLists.txt`](../../CMakeLists.txt) · [`tests/`](../../tests/) · [`buildroot/`](../../buildroot/)
- `CLAUDE.md § Build`, `§ Testing`, `§ Git & releases`.
