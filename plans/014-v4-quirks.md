# V4 quirks — audit & re-verification pass

Status: design note / standing TODO. No version assignment.

**Qt 6.12.0 re-probe DONE (2026-10-22)** — build against
`/opt/Qt/6.12.0/gcc_64` (`cmake -B build-612 -DCMAKE_PREFIX_PATH=...`).
Language surface is **unchanged from 6.8.2**: every ES2018+ probe fails
identically on both — `async`/`await`/`for await` (#2), object spread/rest
(#37), `globalThis` (#32), class fields / private fields / static blocks,
optional catch binding, logical assignment (`??=`), BigInt, `Array.at`/
`flat`/`findLast`, `Object.fromEntries`/`hasOwn`, `String.replaceAll`,
`Promise.allSettled`/`any`, `WeakRef`, `structuredClone`, regexp named groups
and lookbehind. (Numeric separators `1_000` work on both.) The `.then()`
discipline stays. `tests/test-v4-quirks.js` green on both. The full suite
found two real **runtime** changes, filed as new quirks #40 and #41, and
sharpened #38's scope (same on both versions). `test-install-js.sh` failed on
6.12 because the installed binary had no RPATH to `/opt/Qt` and picked up the
system 6.8 libs; fixed 2026-10-28 with `CMAKE_INSTALL_RPATH_USE_LINK_PATH`.

**Qt 6.12.1 (2026-12-30)**, the kit of qt.io and Homebrew's package: 9 of 419 tests failed, all
fixed. New are #45 and #46, and #38 is gone. The rest was known (#40, #41) or a changed message.
It is run weekly now, on Homebrew's Qt (`packaging/ci-homebrew.sh`).

## Why this exists

`CLAUDE.md` carries a list of ~30 "V4 quirks worth knowing before adding
bindings" — hard-won gotchas about how Qt's V4 JS engine (under `QQmlEngine`)
behaves. They've saved real time. **But some of them are stale, over-broad, or
were only ever observed in one narrow case and generalized into a blanket
rule.** A wrong-but-cautious quirk is not free: it makes us rename methods,
mirror enums, add forwarders, and avoid patterns that may actually work — i.e.
we pay a permanent design tax to route around a bug that might be narrower than
written, or already fixed in our Qt.

Concrete precedent (2026-06, commit `3b21ff3`): quirk **#11** claimed
"V4 always calls the shorter one" for same-name overloads, motivating the
`QDateTime` `toString(fmt)` → `format(fmt)` rename. A controlled probe on
**Qt 6.8.2** (the exact build the quirks were "observed on") showed overloads
dispatch correctly by arity (`0/1/2/3`, incl `0-vs-1`, `1-vs-2`) and by param
type for same-arity — the failure did **not** reproduce. The quirk was rewritten
to state empirical behavior + the narrower likely trigger. One down, ~29 to go.

## The task

Do a deliberate pass over **every** numbered quirk in `CLAUDE.md`. For each:

1. **Reproduce the failure** with a minimal probe (temporary `Q_INVOKABLE`s on a
   throwaway/`Sys`-style class, or a tiny `.js`/`.qml`), then revert the probe.
   Same method used in `3b21ff3` — cheap: edit `lib/qore-qml`, rebuild that one
   target, run `qorejs -e '...'`.
2. **Find the true scope.** Does it fire always, or only for a specific type /
   arity / inheritance shape / registration path (`newQMetaObject` vs
   `newQObject` vs declarative `QML_ELEMENT`)? Pin the boundary.
3. **Check if it still applies** on our Qt (currently 6.8.2) — some may be
   fixed-since-observed patch bugs.
4. **Rewrite the note** to match reality: state what was *measured*, the narrow
   trigger, and the actionable rule ("prefer X; only do the workaround if a test
   shows the failure"). Don't delete history — explain what the workaround was
   for and when it's still needed.
5. **Leave a regression test** where practical, so a Qt bump re-checks it.

## Likely suspects to scrutinize first

Quirks most at risk of being over-broad or version-dependent (verify, don't
assume — this list is a starting hypothesis, not a verdict):

- **#14** `QFile::atEnd()` true immediately on `/proc` — DONE (2026-07):
  **confirmed**; readLine/readAll work regardless, gate on string length.
- **#23** `importModule()` only way to run ESM — DONE (2026-07): **confirmed**
  (evaluate rejects `import`/`export` as SyntaxError; importModule sync).
- **#26** Worker messages JSON-serialized — DONE (2026-07): **refined** —
  circular throws TypeError, but functions/undefined/symbols silently dropped.
- **#6** `exit()` sticky — DONE (2026-07): **confirmed** (first call wins).
- **#7** `QCoreApplication::exit()` no-op pre-exec — DONE (2026-07):
  **reconfirmed** (still current Qt 6.x; `singleShot(0)` workaround is the
  documented idiom).
- **#29** duplicate `Binding` on one property — DONE (2026-07): **confirmed**
  (runtime rejects the analogous duplicate property declaration).
- **#5** auto-quit 5 ms (not 0) — DONE (2026-07): **decisively reconfirmed** —
  0 ms kills a 50-hop microtask chain mid-flight; 5 ms completes it.
- **#28** `throwError` during `componentComplete` blocks dispatch — DONE
  (2026-07): C++ path mitigated (tui-screen-base uses `qWarning`); JS
  `Component.onCompleted` throw is a different, non-blocking path.
- **#35** QML `console.*` fills context without `QT_MESSAGELOGCONTEXT` — DONE
  (2026-07): **reconfirmed**, regression `tests/test-log-inference.qml`.
- **#1** inherited `Q_ENUM`s don't propagate through `newQMetaObject()` — DONE
  (2026-07): **refuted for the inheritance case.** They DO propagate.
- **#3** JS signal handlers receive only the FIRST arg of a multi-arg signal —
  DONE (2026-07): **refuted for the `.connect(fn)` JS path.** All args arrive.
- **#8** `console.log` to stderr by default — DONE (2026-07): **confirmed**
  (log→stdout, warn→stderr under qorejs's handler).
- **#9** `globalThis.X` doesn't mutate engine global — DONE (2026-07):
  **refuted/merged into #32.** `globalThis` is undefined; the fn-this global IS
  engine.globalObject() and mutations persist across eval boundaries.
- **#10** `QStringList` from `Q_INVOKABLE` is NOT a JS Array — DONE (2026-07):
  **confirmed and sharpened twice.** Not `Array.isArray`, but it carries the
  FULL `Array.prototype` API (`map`/`filter`/`join`/`forEach`/`indexOf`/…),
  and `.map()`/`.filter()` return a real `Array`. (Batch-2 probe only checked
  `forEach` and wrongly concluded "missing the full Array API"; the doc sweep
  caught it.)
- **#11** same-name overloads — DONE (rewritten 2026-06), use as the template.
- **#12** can't pass wrapper objects as typed C++ `const Foo&` params — DONE
  (2026-07): **confirmed**, mechanism pinned (QVariant copy-construct).
- **#13** `Q_PROPERTY` shadows same-name `Q_INVOKABLE` — DONE (2026-07):
  **confirmed**, property wins, method `TypeError`s.
- **#15** `QTimer::start()` no-arg overload — DONE (2026-07): **clarified** as
  a specialization of #11 (both overloads fire), a declaration reminder.
- **#16 / #20** raw `QObject*` only surfaces slots + `Q_PROPERTY`, not public
  methods; inherited slots not always surfaced — DONE (2026-07): **confirmed**,
  plus the inherited-`Q_PROPERTY`-yes / inherited-slot-no split.
- **#17** uncaught `.then` exceptions swallowed — DONE (2026-07): **confirmed**
  (silent — no stderr, no nonzero exit).
- **#21** singleton `Q_ENUM` via `newQObject()` not auto-surfaced — DONE
  (2026-07): **confirmed** (methods visible, enum values undefined without
  `copyEnumsToJsValue`).
- **#2** `async`/`await` rejected — DONE (2026-07): **reconfirmed on 6.8.2**,
  still rejected (QTBUG-58620). Recheck on each Qt bump.
- **#32** V4 has no `globalThis` — DONE (2026-07): **reconfirmed on 6.8.2**
  (`typeof globalThis === "undefined"`, ReferenceError on use).

## Method notes / cautions

- **Pin the Qt version in every finding.** A quirk's truth value is
  version-scoped; `6.8.2` today, but Buildroot targets may differ. Note the
  version next to each verified claim (as #11 now does).
- **Test all three registration seams** — a quirk true for imperative
  `newQMetaObject`/`newQObject` may not hold for declarative `QML_ELEMENT`
  (the `lib/qore-qml` / `Tui` path), and vice versa.
- **Revert probes before committing** (grep the touched header for the probe
  name → expect 0). Keep the experiment out of the shipped binary.
- This is incremental: knock off a quirk or two whenever touching nearby
  bindings. No big-bang required.

## Done

- #11 same-name overload resolution — verified on 6.8.2, note rewritten,
  regression covered by `tests/test-qore-singletons.js` (`which`, `randomInt`
  exercise 1-vs-2-arg dispatch). Commit `3b21ff3`.
- #1, #2, #3, #12, #16, #20 — batch-verified 2026-07 (Qt 6.8.2). A single
  throwaway `lib/qt-bindings/probe-quirk.h` (moc'd via the `*.h` glob) +
  temporary registrations in `register-all.cpp`, reverted before commit; ran
  via `./build/qorejs /tmp/probe.js`. Findings:
  - **#1 REFUTED (inheritance case).** Inherited `Q_ENUM`s DO propagate through
    `newQMetaObject()`. `ProbeDerived.BOne` (inherited from `ProbeBase`) and
    `ProbeProcNoMirror.NotRunning/Running/Starting` (inherited from `QProcess`,
    which `Q_ENUM`s `ProcessState`) all resolved, at least 2 hops deep
    (`ProbeGrandChild.BOne`). The QML metaobject wrapper walks the inheritance
    chain for enum resolution, even though bare `QMetaObject::indexOfEnumerator`
    does NOT search parents. **The mirror is only required when there is NO
    inheritance relationship:** `JsIoDevice` (enum-only stub, does not subclass
    `QIODevice`) and `JsKeys` (mirrors plain-namespace `tui::Key`/`Modifier`,
    owned by no `QObject`). Reconciles the apparent contradiction with `QFile`
    not surfacing `ReadOnly`: `QIODevice::OpenModeFlag` is **not** `Q_ENUM`'d
    at all (grep `qiodevice.h` — empty), so there is nothing to inherit;
    `JsIoDevice`'s mirror is therefore genuinely load-bearing. `JsProcess`'s
    `ProcessState`/`ExitStatus`/`ProcessError`/`ProcessChannelMode` mirrors are
    redundant on 6.8.2 (left in place — harmless).
  - **#2 RECONFIRMED.** `async function f(){}` → `Uncaught SyntaxError:
    Expected token ','`. Still rejected on 6.8.2; QTBUG-58620 unmoved 6+ years.
  - **#3 REFUTED (`.connect(fn)` path).** A 3-arg `sig.connect(function(a,b,c){
    ...})` handler saw `[7,8,9]`, `arguments.length === 3`. The historical
    "only the first arg" was the **deprecated QML implicit parameter injection**
    (`onSignal: doStuff(p1,p2)` with no formal params), not JS `.connect()`.
    `signalToPromise` already relies on the full-arg behavior
    (`resolve(Array.prototype.slice.call(arguments))`); the "signal must be
    single-arg" prose in the `tui-dialog` example was stale even vs the code.
  - **#12 CONFIRMED + mechanism pinned.** `Q_INVOKABLE byConstRef(const
    ProbeThing&)` threw `TypeError: Passing incompatible arguments to C++
    functions from JavaScript is not allowed.`; the `QVariant` metatype for the
    `QObject`-derived wrapper "does not support destruction and copy
    construction". The `byPointer(ProbeThing*)` overload worked. Rule stands.
  - **#16 CONFIRMED.** On a raw `QObject*` returned from `Q_INVOKABLE`: own
    `Q_SLOT` `slotM()` callable; non-invokable `publicMethod()` → `undefined`.
  - **#20 CONFIRMED + split pinned.** Inherited `QObject::deleteLater` (a slot)
    → `undefined`; inherited `QObject::objectName` (a `Q_PROPERTY`) → string.
    Inherited properties come through, inherited slots do not.
  - **Regression:** `tests/test-v4-quirks.js` (probe-free — rides `QProcess`
    enum resolution for #1 and `signalToPromise`'s array contract for #3).
    #12/#16/#20 are C++ wrapper-authoring constraints; re-run the throwaway
    probe above if a Qt bump is suspected (mirrored/forwarder bindings are the
    safety net, so no permanent fixture).
- **#10, #13, #15, #17 — batch-verified 2026-07 (Qt 6.8.2)** via a second
  throwaway `probe-quirk2.h` (same method), reverted before commit:
  - **#10 CONFIRMED + clarified.** `QStandardPaths.standardLocations(...)`
    returns a value with `Array.isArray() === false` but `.length` and
    `.forEach` present — array-like, not a full `Array`. Convert with
    `Array.prototype.slice.call` for the rest of the `Array.*` API. **(Later
    sharpened — see doc-sweep entry below: it in fact carries the full
    `Array.prototype` API; `.map()`/`.filter()` return a real `Array`. Batch-2
    only probed `forEach` and under-reported.)**
  - **#13 CONFIRMED.** `Q_PROPERTY(QString foo READ foo)` + `Q_INVOKABLE
    foo(int)` on the same class: `obj.foo` reads the property ("prop-value"),
    `obj.foo(5)` throws `TypeError: ... is not a function`. Property shadows.
  - **#15 CLARIFIED.** A live `QTimer` fired on both `start(5)` and `start()`
    (0-arg). Not a dispatch bug — a specialization of #11 (0-vs-1-arg
    dispatch works). The rule is a declaration reminder: when forwarding
    `start()` on a wrapper, declare both overloads (`js-timer.h` does);
    inheriting unmirrored surfaces both anyway.
  - **#17 CONFIRMED.** `Promise.resolve(1).then(function(){ throw new Error })
    ` printed nothing and the process continued — no stderr, no nonzero exit.
    The throw is silently swallowed. Discipline: end `.then` chains with an
    explicit `exit(0)` / `.catch`.
  - **Regression:** `tests/test-v4-quirks.js` extended for #10 (array-like)
    and #15 (both overloads fire). #13/#17 have no permanent JS fixture
    (C++-side / discipline).
- **#8, #9, #21, #32 — batch-verified 2026-07 (Qt 6.8.2)** via `qorejs -e`
  probes (#8/#9/#32) and a third throwaway `probe-quirk3.h` (#21), reverted:
  - **#8 CONFIRMED.** `console.log` survives `2>/dev/null` (→ stdout);
    `console.warn` appears only on stderr. qorejs's `main.cpp` handler routes
    debug/info→stdout, warn/error→stderr, overriding Qt's default-stderr.
  - **#9 REFUTED / merged into #32.** The old claim "`globalThis.X` doesn't
    mutate the engine global" was just #32 in disguise — `globalThis` is
    undefined (ReferenceError on use). The actual engine global IS reachable
    via `(function(){return this})()`, IS `engine.globalObject()` (carries
    `exit`/`argv`/`console`/`QFile`), and mutations via it / implicit `X=` /
    top-level `var` all PERSIST across an `evaluate` boundary (a later
    `setTimeout`/REPL line sees them). From C++ use
    `engine.globalObject().setProperty`; from JS use the fn-this trick or a
    plain assignment.
  - **#21 CONFIRMED.** `ProbeSing` (QObject with `Q_ENUM(PEnum)`) registered
    via `newQObject(instance)` without `copyEnumsToJsValue`: `hi()` worked,
    `POne`/`PTwo` read `undefined`. Contrast `newQMetaObject()` (#1), which
    surfaces `Q_ENUM`s. `copyEnumsToJsValue` is the fix (as `QStandardPaths`
    uses).
  - **#32 RECONFIRMED.** `typeof globalThis === "undefined"`; use throws
    `ReferenceError: globalThis is not defined`.
  - **Regression:** `tests/test-v4-quirks.js` extended for #9 (persistence
    across eval boundary) and #32 (globalThis undefined). #8 is exercised by
    every `console.log`; #21 is a C++-side registration constraint (probe only).
- **#14, #23, #26 — batch-verified 2026-07 (Qt 6.8.2, kernel 6.18)** via
  `qorejs -e` / file probes (no probe class needed):
  - **#14 CONFIRMED.** `/proc/version`: `atEnd()` → true before any read;
    `readAll()` returns the content (`ArrayBuffer`); a `readLine()` loop on
    `String(line).length > 0` drained `/proc/meminfo` in 56 lines. Calling
    `atEnd()` does NOT poison later `readLine()` (it still returns data) —
    just don't gate the loop on it.
  - **#23 CONFIRMED.** `engine.evaluate()` rejects `export`/`import` with
    `SyntaxError: Unexpected token 'export'`/`'import'`; `importModule(path)`
    returns the namespace synchronously (`ns.val === 42`, `ns.isError()` on
    failure).
  - **#26 REFINED.** `postMessage` uses `JSON.stringify`: a **circular**
    payload threw `TypeError: Cannot convert circular structure to JSON`, but a
    **function-valued field was silently dropped** (`postMessage({fn:function(){
    }})` arrived as `{}`, no throw — `JSON.stringify` skips functions). The old
    "non-serializable payloads raise TypeError" was over-broad; only structures
    `JSON.stringify` itself rejects throw, the rest are silently lost. No
    `Date`/`Map`/`Set`/`QObject` survive either.
  - **Regression:** `tests/test-v4-quirks.js` extended for #26 (the
    `JSON.stringify` mechanism — function dropped, circular throws). #14/#23
    are environment/behavior, covered by the prose.
- **#6, #7, #29 — batch-verified 2026-07 (Qt 6.8.2)** via `qorejs -e` / `.qml`
  probes (no probe class):
  - **#6 CONFIRMED.** `exit(7); exit(0)` → process rc 7 (first call wins).
  - **#7 RECONFIRMED.** `exit(0); console.log("X")` prints X — code after
    `exit()` runs because qorejs defers via `QTimer::singleShot(0, ...)`. Web
    corroboration: raw `QCoreApplication::exit()`/`quit()` is a no-op until the
    loop runs (still current Qt 6.x; `singleShot(0, &app, quit)` is the
    canonical workaround qorejs uses). `QCommandLineParser.process()` is the
    terminal exception — it throws a hard-exit sentinel (`plans/done/015-hard-exit.md`).
  - **#29 CONFIRMED (in principle).** No `qmllint` on the box, but the runtime
    rejects the analogous duplicate property declaration (`property int x: 1`
    twice) with "Duplicate property name". The two-`Binding`-element form needs
    a data-property host type to host the runtime probe (fiddly without a Tui
    `Item`); the QML-engine limitation stands.
  - **Regression:** none added — #6/#7 are covered by existing exit/event-loop
    tests; #29 is a QML-engine parse-time rejection.
- **#5, #28, #35 — batch-verified 2026-07 (Qt 6.8.2)** via flip-and-test +
  `.qml` probes:
  - **#5 DECISIVELY RECONFIRMED.** Temporarily set `maybeQuit`'s
    `singleShot(5,…)` → `singleShot(0,…)` and ran a 50-hop pure-microtask
    chain (`p.then(v=>Promise.resolve(v+1))`, no `exit()`, auto-quit the only
    terminator): "FINAL v=50" NEVER printed in 5/5 trials — the 0-shot quit
    fired before the chain drained. Reverted to 5 ms: "FINAL v=50" every
    trial. Short (≤5-hop) chains drain within one tick and DON'T reproduce
    the race — the break needs enough hops that the 0-shot timer event
    interleaves. The 5 ms wall-clock delay is load-bearing; reverted before
    commit.
  - **#28 SCOPE-CLARIFIED.** The blocking path is C++
    `eng->throwError()`-during-`componentComplete` specifically (already
    mitigated: `tui-screen-base.cpp` uses `qWarning` for non-fatal init
    failures). A JS `throw` inside `Component.onCompleted` is a DIFFERENT
    path — probe (`throw new Error` in onCompleted) showed the engine
    reports it and a later `Timer` still fired (`rc=0`). Not re-probed the
    C++ path (re-introducing `throwError` is invasive; the fix is in place).
  - **#35 RECONFIRMED.** QML `console.*` fills `QMessageLogContext`
    (`file`/`line`/`function`) without `QT_MESSAGELOGCONTEXT`, surviving
    RelWithDebInfo — load-bearing for the `Log` plugin's file→category
    inference. qorejs's own `scriptMessageHandler` (`main.cpp`) ignores the
    context and prints `msg` only; #35 matters for the `Log` plugin handler.
    Regression: `tests/test-log-inference.qml` (suite-green).
  - **Regression:** none added — #5 would need the constant flipped (can't
    ship a 0 ms build); #28's C++ path is mitigated; #35 is covered by
    `test-log-inference.qml`.
- **Coverage-mapped the remaining qorejs-invariant quirks (2026-07, 6.8.2).**
  These are not V4/Qt behaviors to refute — they are qorejs's own implemented
  workarounds, each exercised by an existing green test. No probe needed; the
  mapping pins which test re-checks each on a future Qt bump:
  - **#4** (signalToPromise tracker release via `inner.then`) → every
    `signalToPromise` test (`test-qprocess.js`, `test-udp-socket.js`,
    `test-qfilesystemwatcher.js`, …) — a mis-release would hang/auto-quit early.
  - **#18/#19** (DBus typed `operator>>`; don't subclass `QDBusInterface`) →
    `test-dbus.js` + `test-dbus-roundtrip.js` (PASS 5/0 on a session bus here;
    `test-dbus.js` requires `dbus` — skips if absent).
  - **#22** (`EventTracker` stored `thread_local`) → `test-shared-tracker.sh`
    (multi-engine, one tracker) + the worker tests.
  - **#24** (worker `QQmlEngine` built inside the started-lambda) →
    `test-worker.js` (a `moveToThread` regression segfaults).
  - **#25** (`Worker::terminate()` must not chain `finished→deleteLater`) →
    `test-worker-terminate.js` (races/segfaults if chained).
  - **#27** (`TuiItem` default property is `data`, not `children`) →
    `test-tui-data.sh` (routes TuiItem* to children, QObject* to resources).
  - **#30** (`m_renderPending` guards spurious scheduled render during
    `componentComplete`) → `test-tui-render.qml` / `test-tui-render-diff.qml`.
  - **#31** (worker with `onmessage` must `retain()`) → `test-worker-idle-cpu.sh`
    (the flaky-under-load hang this fixed).
  - **#33** (`.then` must execute inside an `evaluate` to register a firing
    reaction) → `test-repl.sh` / `test-repl-tui.sh` (C++-attached `.then` via
    `Repl::evaluate`'s temp-global reroute) + `test-console-server.js`.
  - **#36** (`QLoggingCategory(const char*)` doesn't copy the name) →
    `test-log.sh` / `test-log-inference.qml` (runtime categories; a dangling
    name corrupts output).
  - **#34** (attached-type wrappers forward properties, not methods) — SKIPPED:
    the motivating `LOG.INF` sugar was killed; no shipped code exercises a
    `QML_ATTACHED` method call. Re-probing needs a throwaway attached-type
    plugin (high effort, verified at discovery 6.8.2).

  **Audit status:** all 36 quirks now addressed — 24 reprobed/verified above,
  11 coverage-mapped here, 1 skipped (#34). **#37 was added to `CLAUDE.md`
  after this line was written** and is verified on the same Qt (see its entry
  below), so the current count is 37 addressed / 1 skipped.
- **Doc sweep (2026-07).** The refuted/sharpened quirks had stale restatements
  in `docs/`. Corrected every user- and contributor-facing mention to match the
  rewritten `CLAUDE.md` notes:
  - **#3** (signal args): `13-gotchas.md`, `07-async.md`, `internals/06-v4-quirks.md`
    said "handler gets only the FIRST arg" — now "receives ALL args via `.connect`".
  - **#9** (globalThis): same three said "`globalThis.X` doesn't mutate/stick" —
    now "JS-side mutation reaches the engine global; `globalThis` is just undefined (#32)".
  - **#1** (inherited Q_ENUM): `13-gotchas.md`, `05-qt-surface.md`,
    `internals/01-architecture.md`, `internals/02-adding-a-binding.md`,
    `internals/06-v4-quirks.md` said "inherited don't propagate" — now "they DO
    propagate; mirror only when no inheritance".
  - **#10** (QStringList): `13-gotchas.md`, `10-binary-data.md`,
    `06-qore-namespace.md`, `tui/03-widgets.md`, `internals/06-v4-quirks.md`,
    `README.md` said `.map`/`.join`/`.filter` are absent — **wrong**: QStringList
    carries the full `Array.prototype` API and `.map()` returns a real `Array`.
    (Batch-2 only probed `forEach` and under-reported; the sweep's deeper probe
    caught it. CLAUDE.md #10 + `tests/test-v4-quirks.js` updated to assert
    `map`/`filter`/`join`/`indexOf` + real-Array `.map()`.)
  - **#26** (postMessage): `07-async.md` said functions/undefined/cycles "aren't
    serializable — throws TypeError" — refined: cycles throw, functions/
    undefined/symbols are silently dropped.
- **#37 — verified at discovery 2026-07 (Qt 6.8.2), post-audit.** Not a
  re-verification of an existing note: the quirk was *found* while probing V4's
  ES level for `plans/020-wui.md` §6.4's React-style immutable-state idiom, and was
  written from the probe rather than from a remembered failure. **Object spread
  is rejected** — `({...t, x: 1})` → `SyntaxError: Unexpected token '...'` —
  while **array spread works** (`[...a, x]`). The boundary matters, because the
  two share a token and it would be easy to over-generalize the note into "V4
  has no spread". Also probed and WORKING on the same build: arrows, template
  literals, optional chaining `?.`, nullish coalescing `??`, `Object.assign` —
  which is the workaround (`Object.assign({}, t, {x: 1})`). Sibling of #2 (no
  `async`/`await`): both are V4 ES-level gaps, so re-probe them together on a Qt
  bump. Regression: `tests/test-v4-quirks.js` — the object-spread probe runs
  through `eval()` of a STRING (not a literal in the file), so the `SyntaxError`
  it throws is caught and asserted rather than breaking the test file's own
  parse; array spread + `Object.assign` are asserted working in the same block.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **V4 quirks audit** — `plans/014-v4-quirks.md`: **the sweep is DONE (2026-07, Qt
  6.8.2)** — all 36 numbered quirks addressed: 24 re-probed with throwaway
  `probe-quirk*.h` classes (reverted before commit) or `qorejs -e` probes, 11
  coverage-mapped to the existing green test that re-checks them on a Qt bump
  (#4, #18/#19, #22, #24, #25, #27, #30, #31, #33, #36), 1 skipped (#34 —
  re-probing needs a throwaway `QML_ATTACHED` plugin and no shipped code calls
  an attached method since the `LOG.INF` sugar was killed). The premise held:
  four notes were REFUTED or merged (#1 inherited `Q_ENUM`s DO propagate, #3
  `.connect(fn)` DOES get all args, #9 merged into #32) and four sharpened (#10
  full `Array.prototype`, #15, #26, #28) — each had been costing a real design
  tax in mirrors, forwarders and renames. Regression: `tests/test-v4-quirks.js`.
  A doc sweep corrected the stale restatements of #1/#3/#9/#10/#26 across
  `docs/`. Not in the plan's Done list: **#37** (object spread rejected, array
  spread works), verified at discovery on 6.8.2 after the audit closed. What
  remains is standing, not scheduled: **re-probe on every Qt bump** — #2
  (`async`/`await`, QTBUG-58620) is the one worth watching, since it gates the
  `.then()`-chain discipline the whole tree is written in.


## Full quirk notes (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md quirk list before it was condensed to rules.
CLAUDE.md numbering is unchanged.

These cost real time to discover; reading them first saves a build cycle
per quirk. **Caveat: some may be stale or over-broad** — observed once and
generalized, or fixed in a later Qt. Before letting a quirk constrain a design,
consider verifying its exact scope (see `plans/014-v4-quirks.md` for the audit
method; #11 was rewritten this way on Qt 6.8.2).

1. **Inherited `Q_ENUM`s DO propagate through `newQMetaObject()` (verified
   Qt 6.8.2 — refutes the old blanket rule).** A wrapper that *subclasses*
   the enum-owning Qt class surfaces that class's `Q_ENUM`s unmirrored, at
   least 2 inheritance hops deep (probe: `ProbeDerived.BOne` inherited from
   `ProbeBase`, and `ProbeProcNoMirror.NotRunning/Running/Starting`
   inherited from `QProcess` — all correct). The QML metaobject wrapper
   walks the inheritance chain for enum resolution, even though bare
   `QMetaObject::indexOfEnumerator` does NOT search parents. So: **prefer
   subclassing the Qt class and inheriting its enums; don't mirror
   reflexively.** The mirror is still required when there is NO inheritance
   relationship — `JsIoDevice` (an enum-only stub that does not subclass
   `QIODevice`) and `JsKeys` (mirrors the plain-namespace `tui::Key`/
   `tui::Modifier`, which live on no `QObject`). `JsProcess`'s
   `ProcessState`/`ExitStatus`/`ProcessError`/`ProcessChannelMode` mirrors
   are unnecessary on 6.8.2 (left in place — harmless). **The broader
   cleanup landed (2026-07):** the socket/serial/settings wrappers had their
   hand-written enum mirrors removed and now resolve inheritance-only — the
   only mirrors KEPT are genuinely load-bearing: `BindMode` on the sockets
   and `OpenModeFlag` on `JsSerialPort` (Qt declares these without any
   `Q_ENUM`/`Q_FLAG` at all, so there is nothing to inherit), `SslProtocol`
   on `JsSslSocket` (it's `Q_ENUM_NS` on the `QSsl` namespace, not on the
   class), and `Operation` on `JsNetworkAccessManager` (declared without
   `Q_ENUM`). Regression: `tests/test-v4-quirks.js` (asserts 44 inherited
   names resolve across `QSettings`/`QTcpSocket`/`QUdpSocket`/`QSslSocket`/
   `QSerialPort`).

2. **V4 in Qt 6.8 does NOT accept `async`/`await` syntax.** Use
   `.then()` chains. Promise itself works fine. Rechecked on 6.8.2 (still
   `Uncaught SyntaxError: Expected token ','`); upstream is QTBUG-58620
   ("Add async/await support to V4"), unmoved for 6+ years. Re-check on each
   Qt bump — this gates `.then`-chain ergonomics, so the moment it lands is
   worth a probe.

3. **JS signal handlers receive ALL arguments of a multi-arg Qt signal via
   `.connect(fn)` (verified Qt 6.8.2 — refutes the old blanket rule).**
   Probe: a 3-arg `sig.connect(function(a,b,c){...})` handler saw `[7,8,9]`
   with `arguments.length === 3`. The historical "only the first arg"
   applied to the *deprecated QML implicit parameter injection*
   (`onSignal: doStuff(p1,p2)` with no formal params), not to JS `.connect()`
   callbacks. `signalToPromise` already relies on this — it does
   `resolve(Array.prototype.slice.call(arguments))`, i.e. resolves with the
   FULL arg list for any arity (the `tui-dialog` example unwraps `[0]`
   because its `done` signal happens to be single-arg, not from a hard
   limit). For QML declarative handlers, use explicit formal params
   (`onSignal: (a,b) => ...`); do not rely on deprecated implicit injection.
   Regression: `tests/test-v4-quirks.js`.

4. **`signalToPromise` releases its tracker via `inner.then(release)`,
   not inside the signal handler.** V4 doesn't drain microtasks before
   the next Qt event. Don't undo this in `lib/qore-core/promise.cpp`.

5. **Auto-quit uses a 5 ms `QTimer::singleShot`, not 0 ms (decisively
   reverified 6.8.2).** Flipping the constant to 0 and running a 50-hop pure-
   microtask chain (`p.then(v=>Promise.resolve(v+1))` with no `exit()`,
   auto-quit the only terminator) killed the loop mid-chain — "FINAL" never
   printed in 5/5 trials; with 5 ms it printed `FINAL v=50` every trial. Short
   chains (≤5 hops) drain within the same tick and don't reproduce it; the
   race needs enough microtask hops that the 0-shot timer event interleaves
   before the chain drains. Don't drop the delay. See
   `lib/qore-core/event-tracker.cpp::maybeQuit`.

6. **`exit()` is sticky — first call wins (verified 6.8.2).** `exit(7);
   exit(0)` exits with code 7. See `lib/qore-runtime/exit.cpp`.

7. **`QCoreApplication::exit()` is a no-op if the event loop isn't running
   yet (reconfirmed 6.8.2; still current Qt 6.x).** Code after `exit()` in the
   same evaluate runs (`exit(0); console.log("X")` prints X) because our
   `exit()` defers via `QTimer::singleShot(0, ...)` — the canonical Qt
   workaround (the raw `QCoreApplication::exit()`/`quit()` only signals an
   already-running loop). Note: `QCommandLineParser.process()` needs TERMINAL
   behavior (unwinds evaluate immediately), so it throws a hard-exit sentinel
   instead — see `plans/done/015-hard-exit.md`; `exit()` itself stays deferred.

8. **`console.log` goes to stderr by default in Qt (verified 6.8.2).** We
   install a message handler in `main.cpp` routing debug/info to stdout,
   warn/error to stderr (probe: `console.log` survives `2>/dev/null`,
   `console.warn` only appears on stderr).

9. **V4 has no `globalThis` (see #32), but JS-side global mutation DOES
   reach the engine global (refutes the old "doesn't mutate" claim —
   verified Qt 6.8.2).** `(function(){return this})()` returns the engine
   global object — the SAME one `engine.globalObject()` writes to (it has
   `exit`/`argv`/`console`/`QFile`). Mutations via `(function(){return
   this})().X=`, implicit `X=`, or top-level `var X` all persist to it
   across `evaluate` boundaries (a later `setTimeout`/REPL line sees them).
   So the original "globalThis.X doesn't mutate" was just #32 in disguise:
   `globalThis` is literally undefined (ReferenceError). From C++ use
   `engine.globalObject().setProperty(...)` for explicit control; from JS
   use `(function(){return this})()` or a plain assignment.

10. **`QStringList` from `Q_INVOKABLE` is NOT `Array.isArray` — but it carries
    the full `Array.prototype` API (verified Qt 6.8.2).** `Array.isArray()`
    returns `false`, yet `.length`, `.forEach`, `.map`, `.filter`, `.join`,
    `.indexOf` all work, and `.map()`/`.filter()` return a real `Array`. So
    you can iterate/transform directly; only reach for
    `Array.prototype.slice.call(list)` (or `Array.from`) when something
    strictly checks `Array.isArray`. (e.g. `QStandardPaths.
    standardLocations(...)` returns one.) Regression: `tests/test-v4-quirks.js`.

11. **Same-name overload resolution is mostly fine on 6.8.2, but verify.**
    Empirically (probe over `Sys`, Qt 6.8.2): different-arity overloads
    dispatch correctly by argument count — `0/1/2/3` args, including
    `0-vs-1` and `1-vs-2`, and same-arity overloads disambiguated by param
    type (`int` vs `QString`) also resolve right. Passing more args than
    any overload picks the longest and warns ("Too many arguments").
    The historical failure ("V4 always calls the shorter one") motivated
    renaming `QDateTime`'s `toString(fmt)` to `format(fmt)` (`js-date-time.h`);
    that simple `toString()`-vs-`toString(QString)` shape does NOT reproduce
    on 6.8.2, so the trigger was narrower (likely the three-way C++ overload
    set with the `Qt::DateFormat` enum variant) or a now-fixed patch-level
    bug. Bottom line: prefer distinct arities/types and add a test exercising
    each overload; only rename (`format(fmt)`) if a test shows misdispatch.
    **Corollary (verified, `JsLocale`, Qt 6.8):** a `qint64`-vs-`double`
    overload pair at arity 1 is NOT disambiguable from JS — V4 has no integer
    type, so every JS number is a double and the `double` overload always wins
    (integer `1234567` → double → `'g'` scientific). Don't expose a qint64
    number overload; route integer-valued doubles to the qint64 formatter
    inside the one double overload (`js-locale.h::formatNumber`). Also: V4
    resolves `Object.prototype.toString` over a same-named Q_INVOKABLE, so
    don't name a wrapper method `toString` — call it `format`/`formatNumber`
    (the `JsDateTime::toString→format` rename above is the same clash).

12. **V4 can't pass wrapper objects as typed C++ reference parameters
    (verified Qt 6.8.2).** A `Q_INVOKABLE QString foo(const JsFoo& x)`
    throws `TypeError: Passing incompatible arguments to C++ functions from
    JavaScript is not allowed.` — V4 routes the conversion through
    `QVariant`, whose metatype for a `QObject`-derived wrapper "does not
    support destruction and copy construction", so the ref conversion
    fails; a `foo(JsFoo*)` overload works. Use `QObject*`, `QString`, or
    primitives for wrapper-typed params; never `const JsFoo&`. Regression:
    `tests/test-v4-quirks.js`.

13. **Q_PROPERTY shadows same-name Q_INVOKABLE methods (verified Qt 6.8.2).**
    A `Q_PROPERTY(QString foo READ foo)` makes `obj.foo` read the *property*
    (a string), and a same-name `Q_INVOKABLE QString foo(int)` becomes
    unreachable — `obj.foo(5)` throws `TypeError: ... is not a function`.
    The property wins; use one or the other, never both for the same name.
    (`JsTimer::interval` is property-only for this reason.) Regression:
    `tests/test-v4-quirks.js`.

14. **`QFile::atEnd()` returns `true` immediately on `/proc` files (verified
    6.8.2, kernel 6.18).** Don't gate reads on `atEnd()`. `readLine()` and
    `readAll()` still work fine on a `/proc` file regardless — drive a
    `readLine()` loop on a string-length check (`String(line).length > 0`),
    not `while (!atEnd())`. (Probe got 56 lines from `/proc/meminfo` this way;
    `readAll()` returns the whole thing as an `ArrayBuffer`.)

15. **`QTimer::start()` with no arguments is a separate overload, and both
    dispatch fine (verified Qt 6.8.2).** This is a specialization of #11
    (0-vs-1-arg overload dispatch works), not a V4 dispatch bug: a live
    `QTimer` fired on both `start(5)` and `start()`. The rule is a
    *declaration reminder* — if you forward `start()` on a wrapper, declare
    BOTH `Q_INVOKABLE start(int)` and `Q_INVOKABLE start()` (see `js-timer.h`);
    inheriting `QTimer`'s `start` unmirrored surfaces both anyway.

16. **V4 only exposes slots and `Q_PROPERTY` on a raw `QObject*` returned
    from `Q_INVOKABLE` — regular public methods are invisible (verified Qt
    6.8.2).** Probe: on a returned `QObject*`, the own `Q_SLOT` `slotM()`
    was callable; the non-invokable `publicMethod()` read `undefined`.
    Create a thin wrapper re-exposing needed public methods as `Q_INVOKABLE`
    (see `JsNetworkReplyWrapper`). Regression: `tests/test-v4-quirks.js`.

17. **Uncaught exceptions inside `.then()` callbacks are silently swallowed
    by V4 (verified Qt 6.8.2).** `Promise.resolve(1).then(function(){ throw new
    Error("boom") })` prints nothing — no stderr, no nonzero exit; the process
    continues as if the callback succeeded. The promise rejects but V4 never
    reports it. Always end `.then()` chains with an explicit `exit(0)` (or a
    terminal `.catch`) so a swallowed throw doesn't masquerade as success.

18. **`QDBusArgument::operator>>(QVariant&)` only works for D-Bus variant
    type ('v').** For plain elements use typed `operator>>`. See
    `convertDbusArgument()` in `js-dbus-interface.cpp`.

19. **Don't subclass `QDBusInterface` — its dynamic meta-object crashes V4.**
    Use composition. See `js-dbus-interface.h`.

20. **Inherited `QObject` slots are NOT surfaced through `newQMetaObject()`,
    but inherited `Q_PROPERTY`s ARE (verified Qt 6.8.2).** Probe on a
    `QObject`-derived instance: inherited `QObject::deleteLater` (a slot)
    read `undefined`, while inherited `QObject::objectName` (a `Q_PROPERTY`)
    read back as a string. Re-expose any inherited slot you need as a
    `Q_INVOKABLE` forwarder; inherited properties come through unaided.
    Regression: `tests/test-v4-quirks.js`.

21. **`Q_ENUM`s on singletons registered via `newQObject()` are NOT
    auto-surfaced (verified Qt 6.8.2).** A `newQObject(instance)` of a class
    with its own `Q_ENUM` exposes `Q_INVOKABLE` methods but NOT the enum
    values (probe: `ProbeSing.hi()` worked, `ProbeSing.POne` was `undefined`).
    Contrast with `newQMetaObject()` (#1), which DOES surface `Q_ENUM`s. Use
    `copyEnumsToJsValue()` from `register-all.cpp` (as `QStandardPaths` does).

22. **Bindings that retain `EventTracker` must store the pointer as
    `thread_local`** (Worker threads run their own engine + tracker). The
    tracker is therefore a **per-thread**, not per-engine, resource: to run
    several `QQmlEngine`s on one thread (e.g. an embedded REPL beside a host
    engine), construct **one** `EventTracker` and pass it to every engine —
    binding two different trackers on a thread silently mis-accounts async ops
    (`registerQtBindings` warns on this). The embedding entry point is
    `installRuntimeOn(engine, tracker, opts)` in `lib/qore-runtime`
    (`makeRuntime` is the single-engine CLI wrapper); see
    `examples/embed/shared-tracker.cpp` and `plans/done/005-interactive-hosting.md`.

23. **`QJSEngine::importModule()` is the only way to run ES module code
    (verified 6.8.2).** `engine.evaluate()` rejects `import`/`export` as
    `SyntaxError: Unexpected token 'import'`/`'export'`. Errors come back as a
    value (`ns.isError()`), not thrown; a clean load returns the namespace
    synchronously (probe: `importModule(path).val === 42`).

24. **Worker thread's `QQmlEngine` must be constructed inside the thread's
    started-lambda, not moved via `moveToThread()`.** V4 ties handles to
    the constructing thread.

25. **`Worker::terminate()` must NOT chain `finished -> deleteLater`.**
    Races with dispatch and segfaults. See `JsWorker::terminate()`.

26. **Cross-thread Worker messages are JSON-serialized via the engine's
    `JSON.stringify`/`JSON.parse` (verified, refined 6.8.2).** The old
    "non-serializable payloads raise TypeError" was over-broad — the behavior
    splits by what `JSON.stringify` actually does: **circular structures throw
    `TypeError: Cannot convert circular structure to JSON`** from `postMessage`,
    but **functions / `undefined` / `Symbol` values are silently DROPPED**
    (stringify skips them, so `postMessage({fn: function(){}})` arrives as
    `{}` — no error). Only JSON types survive (no `Date`/`Map`/`Set`/`QObject`
    — they stringify to `{}` or arrays). Verify round-trips; don't assume a
    missing field is a worker bug.

27. **TuiItem's default property is `data`, not `children`.** It routes
    `TuiItem*` to `children` (visual tree) and other `QObject*` to
    `resources`. This allows non-visual QtQml elements (`Timer`,
    `Binding`, `Connections`) and registered Qt bindings (`Process`,
    `TcpSocket`, etc.) to be placed directly inside `Screen { ... }`.

28. **`eng->throwError()` during `componentComplete()` leaves a pending
    JS exception that blocks V4 timer/signal dispatch.** Use `qWarning()`
    for non-fatal Screen init failures (non-TTY stdout, etc.) instead of
    `throwError()`. Only `throwError()` for genuine programmer errors
    (double Screen, wrong thread). (Scope note, 6.8.2: this is the C++
    `eng->throwError()`-during-`componentComplete` path specifically — a JS
    `throw` inside `Component.onCompleted` is the OTHER path and does NOT
    block dispatch: the engine reports it and a later `Timer` still fires.
    The C++ blocking path is already mitigated in `tui-screen-base.cpp` via
    `qWarning`; not re-probed — re-introducing the `throwError` is invasive.)

29. **Multiple `Binding {}` elements on the same property is unsupported
    by the QML engine** (not V4-specific — `qmllint` flags it as
    "duplicate bindings"; runtime also rejects the analogous duplicate
    property declaration with "Duplicate property name", verified 6.8.2).
    Use property expressions for multi-state. Single-condition `Binding`
    works correctly.

30. **Property bindings fire during QML component creation, before
    `componentComplete()`.** `TuiScreen::scheduleRender()` guards with
    `m_renderPending` in the `singleShot` callback so a direct
    `doRender()` in `componentComplete()` cancels the spurious
    scheduled render. Without the guard, the scheduled render overwrites
    `m_lastOutput` with a no-op diff frame.

31. **A Worker with an `onmessage` handler must NOT use the idle auto-quit.**
    The worker's `EventTracker` idle-quit (`topLevelFinished()` → 5 ms
    `loop.quit()`, quirk #5) fires once the worker's top level finishes and
    its async refcount is 0 — but a message handler holds no refcount, so the
    loop self-destructs ~5 ms after start. When idle this is invisible (all
    round-trips finish first); **under CPU load the loop quits mid-conversation
    and later cross-thread `deliver` events hit a dead loop**, stalling the main
    script forever (it never reaches `exit(0)`). Surfaced as a flaky
    `test-sql-worker.js` hang (~45% under parallel load; pipe-vs-file stdout was
    a red herring — both hang). Fix: a worker that registered `onmessage`
    `tracker.retain()`s (long-lived actor, Web Worker semantics —
    `worker-idle.js`: "sits until terminated"); `terminate()` ends the loop
    directly via `m_loop->quit()`. Fire-and-forget workers (no handler) still
    auto-quit when their work drains. See `lib/qore-runtime/worker.cpp`.

32. **V4 (Qt 6.8) has no `globalThis` (reconfirmed 6.8.2).** `typeof
    globalThis` is `undefined`; referencing it throws `ReferenceError`. Reach
    the engine global object from JS via `(function(){return this})()` — the
    SAME object `engine.globalObject()` writes to (verified: it carries
    `exit`/`argv`/`console`/`QFile`). See #9 for why this matters.
    Used by `test-binding-load.js` to assert
    the `require('qore:<name>')` loader installs no globals.

33. **V4 only registers a *firing* Promise reaction when `.then` is called from
    inside a JS script (`engine.evaluate`).** A post-evaluate C++ call
    `r.property("then").call({...})` on a held `QJSValue` promise registers
    nothing that ever fires — the resolve/reject handler is silently dropped,
    even for an already-resolved promise, and even if you retain the promise +
    handler `QJSValue`s so GC isn't the cause. Promise microtask drain is tied
    to `evaluate` boundaries (cf. #4), so `.then` must execute within one. To
    attach a handler from C++, route the promise through a temp global and
    `.then` it inside a fresh `evaluate` (mirrors the user's own inline
    `.then(...)`, which works for both immediate and delayed settlement). See
    `Repl::evaluate` in `lib/qore-runtime/repl.cpp`.

34. **V4 attached-type wrappers forward only property reads, not methods.**
    Accessing an attached type by name in JS (`Foo.bar` where `Foo` is a
    `QML_ATTACHED` type) resolves `bar` only if it's a value/`QObject*`-typed
    `Q_PROPERTY` on the attached object — methods, slots, and function-valued
    (`QJSValue`) properties all read back `undefined`. So `LOG.module` (a
    property) works but `LOG.INF(...)` (a method/slot) cannot; reach the same
    object through a `QObject*`-valued property (`LOG.self.INF(...)`) and the
    slot is callable. The forwarding lives in `QQmlTypeWrapper::virtualGet`, so
    declarative vs imperative registration does not change it (verified Qt
    6.8.2). Killed the attached-`LOG.INF` sugar in `plans/done/010-qml-logging.md` §3.2.
35. **QML `console.*` fills `QMessageLogContext` independent of
    `QT_MESSAGELOGCONTEXT` — C++ `qC*` does not.** A `qInstallMessageHandler`
    callback receives `file`/`line`/`function` for every QML `console.log`/
    `info`/`warn`/`error` call — `file` is the emitting `.qml` source URL,
    `function` is `"expression for <handler>"` — and this survives a
    Release/RelWithDebInfo build with **no** `QT_MESSAGELOGCONTEXT` define.
    C++ `qCInfo(cat) << …` is the opposite: its context is macro-captured
    (`__FILE__`/`__LINE__`/`Q_FUNC_INFO`) and strips to `<null>`/`0` in
    non-debug builds unless `QT_MESSAGELOGCONTEXT` is defined. The QML engine
    sets the context from its own V4 frame tracking, bypassing the macro path.
    `context.category` is `"qml"` for bare console calls, or the
    `LoggingCategory` name when passed as the first arg (`console.info(cat,…)`).
    Load-bearing for `plans/done/010-qml-logging.md`: file→category inference works under
    stock qorejs/qoreml with no rebuild. Verified Qt 6.8.x (local probe);
    regression: `tests/test-log-inference.qml`. (Note: qorejs's own
    `scriptMessageHandler` in `main.cpp` ignores the context and prints `msg`
    only — #35 matters for the `Log` plugin's handler, which DOES use
    `context.file` for inference.)
    **Corollary (cost real time, 2026-07-28):** because the category follows the
    EMITTING frame's file, a helper that logs a probe record on a caller's behalf
    discovers ITS OWN category, not the caller's. Moving
    `discoverOwnCategory()` into a shared module (`app/qorejs/remote-shared.js`)
    therefore muted the wrong category and put the remote hosts' own narration
    back on the wire. Pass a probe CLOSURE defined in the calling file
    (`shared.discoverOwnCategory(function () { print(""); })`) — the closure's
    frame is what inference reads. Regression: `tests/tui/test-rung5-log.sh`.

36. **`QLoggingCategory(const char*)` does NOT copy the name — it stores the
    pointer verbatim.** Qt's design assumes the `Q_LOGGING_CATEGORY` macro's
    string-literal storage (static duration). Constructing a runtime category
    from a temporary (`new QLoggingCategory(name.toUtf8().constData())`) leaves
    a **dangling name pointer**: `categoryName()` and the handler's
    `context.category` read freed memory. A 1-char name (`"n"`) survives by
    luck (the freed byte isn't reused yet); a 3-char one (`"net"`) corrupts.
    Own the UTF-8 for process lifetime and pass a stable pointer —
    `LogCore::acquireCategory` keeps a `QList<QByteArray>` of names and passes
    `last().constData()` (the implicitly-shared buffer is stable even as the
    list reallocates and moves the QByteArray handles). Cost real time to find
    (the "n" test hid it); verify any future runtime `QLoggingCategory` the
    same way. Verified Qt 6.8.x.

37. **V4 (Qt 6.8.2) rejects object spread (`{...t, x: 1}`) —
    `SyntaxError: Unexpected token '...'` — while ARRAY spread
    (`[...a, x]`) works.** Also verified working: arrows, template
    literals, optional chaining `?.`, nullish coalescing `??`,
    `Object.assign`. Write immutable-update code as
    `Object.assign({}, t, {x: 1})`. Sibling of quirk #2 (no
    `async`/`await`); re-probe on Qt bumps. Bites the React-style
    state idiom in `plans/020-wui.md` §6.4.

38. **V4 (Qt 6.8.2, 6.12.0) has no temporal dead zone for closure writes
    to `let`.** A write from a NESTED function (handler, callback, arrow) to
    a `let` before its declaration runs does NOT throw ReferenceError (only a
    compile-time `Variable "x" is used before its declaration` warning); the
    write lands, then the declaration statement re-initializes the binding —
    `let x;` resets it to `undefined`, `let x = v` to `v`. **Sharpened
    2026-10-22:** a direct same-scope write or read before `let`, and a
    closure READ, all throw ReferenceError as specified; a closure write to a
    `const` throws TypeError. Only the closure-write case is silent — which
    is exactly the signal-handler shape below.
    Bites signal-driven scripts that declare state BELOW the call that can
    fire handlers synchronously: `QBluetoothDeviceDiscoveryAgent.start()`
    emits `deviceFound` synchronously for devices BlueZ has cached (rssi 0),
    so a handler assigning `ctrl = Bluetooth.central(d)` ran before
    `let ctrl;` and lost the controller (2026-10-19). Declare state before
    starting anything that emits; `var` sidesteps it. **Gone in Qt 6.12.1**
    (2026-12-30): the write throws `ReferenceError: x is not defined`, so what
    lost a value there stops the handler here. Regression:
    `tests/test-v4-quirks.js` #38 (accepts either).

39. **`importModule()` of a file already `require()`d segfaults (Qt 6.8.2).**
    `require("./a")` then `importModule("./a.js")` on the same CommonJS file
    crashes in `QV4::Module::evaluate()` (from `QJSEngine::importModule`);
    `importModule` alone on that file throws a clean `ReferenceError`
    (`module is not defined`). Likely the engine's per-URL compilation-unit
    cache hands the script-compiled unit to the module path. Found
    2026-10-19 while testing the JS install. **Worked around (2026-10-19):**
    `RequireHost` records every path it COMPILED (`compiledAsScript` — a
    module whose body throws is never cached but still poisons the URL; a
    syntax error compiles nothing), and `ModuleLoader` refuses those with a
    TypeError naming #39. Importing FIRST stays allowed (the module unit is
    cached, a later require() compiles cleanly). The main script of a process
    or a Worker counts as well (2026-12-25). Not covered: a URL compiled as
    script by QML (`import "x.js"`), which still crashes: nothing tells the
    loader about it. Regression probe: `tests/test-v4-quirks.js` #39 (out
    of process, asserts the TypeError, catches a regressed guard as a
    crash).

40. **JS `null`/`undefined` into a `QString` parameter changed in Qt 6.12.**
    Qt 6.8.2 passes `""` for both; Qt 6.12.0 applies ToString and passes
    `"null"` / `"undefined"` (probe: `QFile.setFileName(null)` then
    `fileName()`). Found 2026-10-22 by `test-log.sh`: `hexdump(null, buf)`
    printed a `null` label line. A binding whose QString param treats null as
    "absent" must take `QJSValue` and test `isNull()`/`isUndefined()`
    (`Logger::hexdump` now does). Constructors routed through our own
    argument handling (`new QFile(undefined)`) are unaffected. Regression:
    `tests/test-v4-quirks.js` #40 (accepts either known state).

41. **Qt 6.12 type loader trusts its cached directory listing.**
    `QQmlTypeLoader::fileExists` answers from a per-directory listing cached
    the first time anything in that directory loads; if the file is missing
    from the cache but `QFileInfo::exists` sees it, the load fails with
    `File name case mismatch`. So a `.qml` written into a directory AFTER a
    sibling document there was loaded cannot be loaded (Qt 6.8.2 re-checks
    the disk). Found 2026-10-22 by `tests/tui/test-rung5-source.sh`:
    `remote-state-host.js` loaded `holder.qml` from its temp dir, then wrote
    the device-served app beside it. Qt 6.11.3 does the same (Buildroot build
    under QEMU, 2026-12-26). Fix: write generated/served documents to
    a directory nothing has loaded from yet (`<tmp>/src`). Regression:
    `tests/test-v4-quirks.js` #41 (accepts either known state).

42. **`QQmlContext::setContextProperty()` can leave a freed name behind.**
    The name is looked up in V4's identifier table without a write barrier. When
    an incremental garbage collection has already marked, and nothing alive uses
    the name (the page that did was just destroyed), the sweep frees the string
    although the new context refers to it. The next collection crashes in
    `QV4::MarkStack::drain`. Needs a heap that takes longer than one 5 ms slice to
    mark, so a slow CPU meets it sooner; not with `QV4_GC_TIMELIMIT=0`. Qt 6.8.2,
    and the code is unchanged in `dev` (looked up 2026-12-25). Found by
    `tests/test-wui-sync.qml`, which crashed in every run. Fix: a name goes
    through a helper that keeps it in an object the engine owns
    (`WuiSlot::setName`; `lib/tui` uses context objects instead). An embedding application that
    calls `setContextProperty()` on a running engine has the same problem.

43. **A trailing `undefined` is no argument when an overload is chosen.**
    V4 counts the arguments up to the last one that is not `undefined`, and a
    default argument in C++ is an overload to it: `t.start(undefined)` runs
    `QTimer.start()`, not `start(0)`. A binding cannot tell `resolve(undefined)`
    from `resolve()` (Qt 6.8.2). Found 2026-12-25 with `PairingAgent`, where an
    empty `resolve()` accepted a pairing (it refuses since 2026-12-26). Regression: `tests/test-v4-quirks.js` #43.

44. **A null `QByteArray` reaches JS as a detached `ArrayBuffer`.** Its `byteLength` is
    0 and `toString()` gives "", but `new Uint8Array(buffer)` throws "Type error"
    (Qt 6.8.2: V4 calls a buffer detached when its data pointer is null). Qt returns a
    null one wherever there is nothing to read, `QFile::readAll()` of an empty file for
    one. An empty `QByteArray` that is not null is fine: `toScript()` in `js-bytes.h`.
    Found 2026-12-25. Regression: `tests/test-v4-quirks.js` #44.

45. **Since Qt 6.12 an engine says `destroyed()` before V4 is gone.** `~QJSEngine()` deleted
    V4, and with it every object that JS owns; now V4 goes with the private part of the
    engine, after the signal and after the engine's children. An object that is deleted in a
    handler of `destroyed()` still has its connections to JS functions, which are called, and
    a QML object with a binding on it evaluates that binding without an engine: a segfault in
    `QQmlBinding::update()`. Found 2026-12-30 with 6.12.1 by `tests/tui/test-rtt-tui.sh` and
    `test-exit-live-objects.sh`: a pinned socket or RTT session at the end of the process.
    Fix: `GcPin` collects such objects and deletes them when `delete engine` has returned
    (`GcPin::deleteLeftovers()`, from `~EventTracker()` and `~JsSession()`). A host without
    both leaves them to the event loop. Regression: `tests/test-exit-live-objects.sh`.

46. **Since Qt 6.12 `QJSEngine::importModule()` returns what the module threw.** With 6.8 the
    exception stays in the engine (`hasError()`). An `Error` can be told from a namespace, but
    `throw "a string"` in a `.mjs` looked like success: exit code 0, nothing on stderr. Fix:
    `importJs()` takes for a namespace only an object without a prototype. Found 2026-12-30
    with 6.12.1. Regression: `tests/test-script-errors.sh`.
