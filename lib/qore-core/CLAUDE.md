# qore-core — plugin contract (event-tracker, promise, js-call, js-args, hard-exit, gc-pin)

Quirks (numbers per `plans/014-v4-quirks.md`):

4. **`signalToPromise` releases its tracker via `inner.then(release)`**, not in
   the signal handler (V4 doesn't drain microtasks before the next Qt event).
   Don't undo in `promise.cpp`.
5. **Auto-quit uses a 5 ms `QTimer::singleShot`, not 0** — 0 kills long
   microtask chains (`event-tracker.cpp::maybeQuit`).
6. **`exit()` is sticky — first call wins.**
22. **Tracker is per-THREAD** (`thread_local`); several engines on one thread
    share ONE tracker.

A binding that retains the tracker must `GcPin` its wrapper (`KeepAlive` in `gc-pin.h`
does both) and release in its destructor: an engine can go (Session, Worker) while the process
stays. `GcPin` deletes a pinned object with its engine, but only when V4 is gone, too (quirk
#45): in `~EventTracker()`, and `~JsSession()` calls `GcPin::deleteLeftovers()`.

Never judge a JS call by `result.isError()`: a thrown string is missed, a
returned `Error` taken for thrown. `evaluateJs`/`importJs`/`JsCaller`
(`js-call.h`) say `threw`.

`js-args.h`: `engineOf(this)` is a wrapper's engine, however it was made — never keep
one per thread or per plugin, sessions share both. `portArg` (RangeError), `bytesOf`/
`bytesOrText` (ArrayBuffer and typed arrays). `handToScript()` (`gc-pin.h`) gives an
object that has done its work to the garbage collector. `accept-guard.h` is header-only,
for plugins that link Qt Network.

Hard exit (`plans/done/015-hard-exit.md`): `QCommandLineParser.process()`/
`showHelp`/`showVersion` throw a sentinel recognized at the `engine.evaluate`
boundary (`exitCodeOf`, `lib/qore-runtime/runner.cpp`) — terminal in JS mode
only; `exit()` itself stays deferred.
