# Log plugin (`plans/qml-logging.md`, `docs/qorejs/14-logging.md`)

- Fullscreen apps call `Log.muteChain(true)`.
- Quirk #34: attached-type wrappers forward only property reads, not methods —
  reach methods via a `QObject*` property (`LOG.self.INF(...)`).
- Quirk #35: QML `console.*` fills `QMessageLogContext` (file/line/function)
  without `QT_MESSAGELOGCONTEXT`; C++ `qC*` doesn't. Category inference follows
  the EMITTING frame's file — a shared helper logging for a caller must take a
  probe CLOSURE defined in the caller's file (`tests/test-log-inference.qml`).
- Quirk #36: `QLoggingCategory(const char*)` stores the pointer — own the UTF-8
  for process lifetime (`LogCore::acquireCategory`). Test with multi-char names.
