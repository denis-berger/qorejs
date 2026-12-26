# Log plugin (`plans/done/010-qml-logging.md`, `docs/qorejs/14-logging.md`)

- Layout (`plans/done/029-log-library.md`): `core/` = SHARED `libqorelog.so`
  (`QoreLog::Core`, public headers `<qorelog/*.h>`) holding the ONE
  process-global `LogCore`, Qt6::Core ONLY (no QJS/Qml — origin via
  `LogCore::setOriginResolver`); `qml/` = the `Log` QML module over it. Never make
  the core STATIC on desktop (two LogCores, two chained handlers). QML plugins
  install via `qorelog_install_qml_plugin` (`$ORIGIN` RUNPATH to the lib dir).
  Public C++ types live in `namespace QoreLog`. `lib/log` also builds
  standalone (`find_package(QoreLog)`); after touching its CMake or public
  headers run `lib/log/tests/check-standalone.sh` (also builds + runs
  `examples/`). User docs: `README.md` here (library) + the qorejs guide.
  `examples/*` = self-checking (exit 0) apps against an INSTALLED package;
  qorejs-specific log examples stay in the top-level `examples/`.
- Origin event filter sees SENT events too: anything in the log path that
  sends an event to a host-owned object (e.g. `setParent` → `ChildAdded`)
  clears the record's origin. Keep the emit path event-free.
- Fullscreen apps call `Log.muteChain(true)`.
- `Log` is also in workers: a `Logger` belongs to its thread (`Logger::forName()`), backends
  to the main one (`addBackend()` and `callbackBackend()` refuse a worker).
- A backend warns about itself with `report()`, never `qWarning()`: it would get its own
  warning, warn again, and so on. Records carry `via` for that, the backends they came from.
- Values from a script: a wrong one is `LogCore::misuse()` (a TypeError through the reporter
  the QML module installs), settings are checked in `LogBackend::problem()`. Values from a
  peer (`applyLogFilter()`) must not throw past the limits that come after them.
- Whatever a socket brings or does not take has a limit (`kMax…` in `network-backend.cpp`).
- `LogCore` is never destroyed and nothing it uses may be: messages come until the process
  is gone. Work at the end belongs in `LogBackend::finish()`.
- Quirk #34: attached-type wrappers forward only property reads, not methods —
  reach methods via a `QObject*` property (`LOG.self.INF(...)`).
- Quirk #35: QML `console.*` fills `QMessageLogContext` (file/line/function)
  without `QT_MESSAGELOGCONTEXT`; C++ `qC*` doesn't. Category inference follows
  the EMITTING frame's file — a shared helper logging for a caller must take a
  probe CLOSURE defined in the caller's file (`tests/test-log-inference.qml`).
- Quirk #36: `QLoggingCategory(const char*)` stores the pointer — own the UTF-8
  for process lifetime (`LogCore::acquireCategory`). Test with multi-char names.
