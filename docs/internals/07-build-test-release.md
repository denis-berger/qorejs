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
  only `Core` + `Qml` (+ `libqore-core.so`).

## Testing

The runner is [`tests/run-tests.sh`](../../tests/run-tests.sh). It resolves
`QOREJS_BIN` (default `../build/qorejs`, fails early if unbuilt), then:

- **Phase 1** — every `test-*.{js,mjs,qml}` (maxdepth 2), each run via `qorejs`,
  must **exit 0**.
- **Phase 2** — every `test-*.sh` (incl. `tests/tui/*.sh`), each must exit 0.

Two first-5-lines directives:

- `// args: …` — extra argv passed to the script.
- `// requires: <name> …` — SKIP the test unless the named `Qore.<Name>` plugin
  was built (so a `QOREJS_BUILD_NETWORK=OFF` build doesn't fail network tests).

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
| `tests/helpers/dbus-server.py` | Python helper for the D-Bus round-trip test. |

`tests/test-examples.js` runs the `examples/` as subprocesses via `QProcess`.

## Conventions recap

- **C++**: 4-space indent, Qt naming (`camelCaseMethods`, `m_`), no exceptions
  (surface via `engine.throwError`/rejected promises).
- **QML imports carry no version — ever.** `import Tui`, not `import Tui 1.0`
  (Qt 6.5+ auto-resolves latest). Remove any stray version in the same commit.
- **In QML use `Qt.exit(code)`**, not the qorejs `exit()` global — the `Tui`/`Qore`
  modules must run under `qoreml`, which defines no JS globals.
- **Docs**: user-facing in `docs/qorejs/` + `docs/tui/`; contributor-facing here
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
3. `git tag vX.Y <commit>` (lightweight).
4. Push the tag; `.github/workflows/release.yml` builds the `.deb`s into a draft
   release. Try them on a 32-bit and a 64-bit Pi, then publish it
   ([Debian packages](../qorejs/12-buildroot.md#debian-packages)).

Buildroot packaging lives in `buildroot/package/qorejs/` (uses the `cmake-package`
infra; `BR2_PACKAGE_QOREJS_*` mirror the `QOREJS_BUILD_*` gates). See
[`docs/qorejs/12-buildroot.md`](../qorejs/12-buildroot.md).

### Commit conventions

- **Commit on the current branch** — no branch-before-commit reflex — but **always
  ask before committing** (finishing a feature is not an implicit commit request).
- **Omit the `Co-Authored-By` trailer** from commits and PR bodies.

## See also

- [`CMakeLists.txt`](../../CMakeLists.txt) · [`tests/`](../../tests/) · [`buildroot/`](../../buildroot/)
- `CLAUDE.md § Build`, `§ Testing`, `§ Git & releases`.
