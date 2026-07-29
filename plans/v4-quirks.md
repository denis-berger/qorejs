# V4 quirks — audit & re-verification pass

Status: design note / standing TODO. No version assignment.

## Why this exists

`CLAUDE.md` carries a list of ~30 "V4 quirks worth knowing before adding
bindings" — hard-won gotchas about how Qt's V4 JS engine (under `QQmlEngine`)
behaves. They've saved real time. **But some of them are stale, over-broad, or
were only ever observed in one narrow case and generalized into a blanket
rule.** A wrong-but-cautious quirk is not free: it makes us rename methods,
mirror enums, add forwarders, and avoid patterns that may actually work — i.e.
we pay a permanent design tax to route around a bug that might be narrower than
written, or already fixed in our Qt.

Concrete precedent (2026-06, commit `8732708`): quirk **#11** claimed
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
   Same method used in `8732708` — cheap: edit `lib/qore-qml`, rebuild that one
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
  exercise 1-vs-2-arg dispatch). Commit `8732708`.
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
    terminal exception — it throws a hard-exit sentinel (`plans/done/hard-exit.md`).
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
  ES level for `plans/wui.md` §6.4's React-style immutable-state idiom, and was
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
