# Homebrew, and qorejs on macOS

Status: slice 1 is written and runs (2026-12-30); the rest is a plan. Decided by the owner: Linux
first, macOS second, both against Homebrew's own Qt (§7).
Needs a public repository and a pushed tag (`plans/034-wui-github-pages.md`, `docs/qorejs/12-buildroot.md`).

## 1. Idea

Scripts and applications in other repositories should be able to say "needs qorejs", and one command
installs it, on a Linux PC, in CI and later on a Mac. The `.deb` does that for Debian, Ubuntu and
Raspberry Pi OS only, and without an apt repository nothing updates it.

```ruby
# Brewfile of another project, installed with `brew bundle`
brew "denis-berger/tap/qorejs", trusted: true
```

The scripts keep `#!/usr/bin/env qorejs`.

Not a goal: a place in homebrew-core, 32-bit ARM (Homebrew has none), a build for Windows.

## 2. What was measured

On 2026-12-29, from Homebrew's formula index and the sizes of its packages. Nothing was installed.

| | Packages | Download |
|---|---|---|
| Qt for all our modules, Linux x86_64 | 103 | 943 MB |
| The same on macOS arm64 | 39 | 136 MB |

On Linux, Homebrew's `qtbase` depends on GTK and Mesa, and Mesa on LLVM (538 MB alone). qorejs uses
nothing of it, but `qtbase` is one package. It is paid once per computer; a CI job wants a cache.
(Installed on 2026-12-30 it was less: 96 packages with CMake and Ninja, 287 MB, no Mesa and no LLVM.)

Further facts:

- Homebrew has Qt 6.12.1 and always the newest, for Linux x86_64 and arm64 and for macOS arm64.
- V4 was probed with 6.12.0 on 2026-10-22, and the whole suite ran then (`plans/014-v4-quirks.md`).
  What came later was tested with 6.8 only.
- qorejs uses no private Qt API, so a binary keeps loading after an update of Qt 6. Behavior can still
  change (quirks #40 and #41).
- Homebrew has no `yoga`.
- Since Homebrew 6.0 a tap needs trust. `brew install denis-berger/tap/qorejs` gives it to this one
  formula; a Brewfile needs `trusted: true`.

Not tried: a formula, any compiler on macOS.

## 3. The formula

Repository `denis-berger/homebrew-tap`, with `Formula/qorejs.rb`. One formula for both systems, built from
the source of the tag:

- `depends_on` `qtbase`, `qtdeclarative`, `qthttpserver`, `qtserialport`, `qtwebsockets`, `qtconnectivity`;
  `cmake` and `ninja` for the build.
- Yoga as a `resource`, linked statically, with version, checksum and patch of `buildroot/package/yoga`.
- `depends_on :linux` until §5 is done, so a Mac gets a clear message.
- `test do`: `qorejs -e`, a `.qml` with `import Tui`, `require("qore:sql")`.

Bottles (binary packages) come from the workflows that `brew tap-new` writes: a pull request builds
and tests, a second workflow publishes. Without a bottle everybody compiles qorejs. With one, only
Qt is downloaded.

`packaging/homebrew-formula.sh` writes version and checksum into the formula. For a release the owner
runs it after the tag is pushed and opens the pull request in the tap. A workflow that does it needs a
token for the second repository; later, if it is a burden.

To find out in the trial:

- **The path to Qt.** `CMAKE_INSTALL_RPATH_USE_LINK_PATH` may write the folder of one Qt version into
  the binary, which the next `brew upgrade` deletes. It has to be `HOMEBREW_PREFIX/lib` or `opt`.
- `applicationDirPath()` behind the link in `bin`: modules and shipped JavaScript must be found in the
  folder of the package.
- `Qore.Bluetooth` and `Qore.DBus` with Homebrew's BlueZ and D-Bus libraries, but the system's daemons.
- The certificates of Homebrew's OpenSSL for `https`.

## 4. The newest Qt

An update of Qt in Homebrew reaches users without a release of ours. So a workflow of this repository
builds against Homebrew's Qt on Linux and runs the whole suite: once a week, and before a tag by
hand. What fails there is a new V4 or Qt quirk and goes to `plans/014-v4-quirks.md`. The fix is a new release
or a `revision` of the formula with a patch.

This job comes first. It answers if the suite passes on 6.12.1, before there is a tap.

## 5. macOS

What the code needs, from reading only:

| Place | Now | macOS |
|---|---|---|
| `lib/qore-runtime/signal-handler.cpp`, `lib/tui/terminal/local-ansi-tty.cpp` | `pipe2()` | `pipe()` and `fcntl()`, one helper for both |
| `lib/qore-runtime/native-bindings.cpp` | `lib<name>.so` | the suffix CMake used for the module |
| `cmake/qml-install.cmake`, `lib/log/CMakeLists.txt` | `$ORIGIN`, `PATTERN "*.so"` | `@loader_path`, the suffix as above |
| `lib/qt-bindings/bluetooth/js-le-phy.cpp` | HCI socket | `QOREJS_BUILD_BLUETOOTH=OFF` at first; Core Bluetooth also wants permission |
| `lib/qt-bindings/jlink/jlink-api.cpp` | Linux folders of SEGGER | `/Applications/SEGGER` |

What stays Linux only: the BlueZ parts (`lib/bluez-*.js`) and everything else that talks to a service of
a Linux system over D-Bus. The documentation says so in one table.

**The tests are the larger part.** 41 files name `/proc`, mostly `/proc/self/exe` for the binary; one
way to ask for it (`$QOREJS_BIN` or a property) replaces that. Of 241 shell tests, 117 use GNU
tools (`timeout`, `readlink -f`, `stat -c`, `script`). On the runner `coreutils` from Homebrew gives
most of them, `script(1)` has other options. A test that is about Linux says `SKIP:`.

A person with a Mac should look at TUI once in Terminal.app and in iTerm2: colors, mouse, keys.

## 6. Slices

1. **Homebrew's Qt in CI, Linux.** The workflow of §4: Yoga, build, suite, `packaging/smoke.sh`. Works
   while the repository is private.
2. **Tap for Linux.** Formula with bottles, `packaging/homebrew-formula.sh`, `README.md`,
   `docs/qorejs/12-buildroot.md`, and a page section "qorejs in another project": Brewfile and a GitHub
   Actions job with a cache. Needs the public repository.
3. **macOS builds.** The table of §5, a macOS runner in the workflow of slice 1 with `smoke.sh`.
4. **macOS tests.** `/proc` and GNU tools out of the way, the suite on the runner.
5. **macOS in the tap.** Bottles, `depends_on :linux` goes, the table of what is Linux only.

## 7. Decisions

| | Question | Answer |
|---|---|---|
| D1 | Homebrew's Qt, or an archive of our own with Qt inside (about 26 MB on Linux) | Homebrew's Qt (owner, 2026-12-29). Larger, but one formula for both systems, and security updates of Qt and OpenSSL come from Homebrew |
| D2 | Order | Linux, then macOS (owner, 2026-12-29) |
| D3 | One formula or a lean one, too | one, with all plugins: the download is `qtbase`, not our plugins |
| D4 | Formula in this repository or in a tap | a tap: `brew` wants the name `homebrew-<name>` for the short form |
| D5 | Which macOS | what Homebrew has bottles for, arm64 only |

## Status record

### Slice 1, Homebrew's Qt in CI (2026-12-30)

`packaging/ci-homebrew.sh`, started by `.github/workflows/homebrew.yml` once a week and by hand. Yoga
comes from `packaging/yoga.sh`, which `yoga-wasm.sh` uses as well. Run on Debian 13 with a private copy of
Homebrew's folder and `g++-13`, the compiler of the runner: 419 tests, none failed, 3 skipped, and
`smoke.sh` loads every plugin. The first run on GitHub took 13 minutes, and one test failed there: the
`dbus-send` of Ubuntu 24.04 takes no variant in a dict. The test uses `gdbus` now, like the others.

The suite did not pass on 6.12.1 before. 9 tests failed. Behind four of them were three defects of qorejs:

- a crash, or a call of a handler, at the end of a process with an open socket or RTT session (quirk #45);
- `throw "a string"` in a `.mjs` ended with exit code 0 (quirk #46);
- after an answer to `HEAD`, `HttpServer` answered nothing more on that connection: Qt waited for the
  end of a body that is not there.

The others were tests that knew one Qt only (quirks #38, #40, #41, status 431 for too many headers, the place
in a QML error).

Of what §3 wanted to find out:

- **The path to Qt** is right as it is: the RUNPATH has `/home/linuxbrew/.linuxbrew/lib`, no version.
- **The system bus is not found.** Homebrew's libdbus looks in Homebrew's `var/run/dbus/`, where nothing
  listens, so BlueZ and Avahi are not there. `DBUS_SYSTEM_BUS_ADDRESS=unix:path=/run/dbus/system_bus_socket`
  helps, and the script sets it. The formula needs it as well: a wrapper, or a default in `Qore.DBus`.
- **`https`** works with Homebrew's certificates.
- Homebrew's `python3`, first on the `PATH`, has no `dbus` and no `gi`: the tests need the system's.
- Open until there is a formula: `applicationDirPath()` behind the link in `bin`.
