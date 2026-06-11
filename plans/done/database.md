# v0.6 — Database module (planning)

A working document for the `QtSql` integration in qorejs. Goal: expose
SQLite (and optionally other Qt SQL drivers) to scripts via a thin wrapper
layer, keeping the JS API as close to Qt's own API as possible — consistent
with the project's core principle that Qt's docs are the qorejs manual.

---

## 1. Scope

**In:**
- `QSqlDatabase` — open/close connections, driver selection, connection
  naming.
- `QSqlQuery` — prepare, bind, exec, iterate, value access.
- `QSqlError` — error details surfaced as a plain JS object (not a wrapper
  class — it's a value type with no signals or mutation after creation).
- `QSqlRecord` — field name → value lookup on the current row; returned by
  `QSqlQuery::record()`.
- SQLite driver (`QSQLITE`) as the primary target; other drivers work if
  the host Qt build includes them — qorejs doesn't gate on driver name.
- Synchronous API only (Qt SQL is inherently synchronous; there is no
  async Qt SQL API to wrap).
- `QSqlDatabase::transaction()` / `commit()` / `rollback()`.
- Named and positional parameter binding (`:name` and `?`).
- `lastInsertId()`, `numRowsAffected()`, `size()` on `QSqlQuery`.

**Out:**
- `QSqlTableModel` / `QSqlQueryModel` — model/view, requires QtWidgets
  or at least is not useful in a script context.
- `QSqlRelationalTableModel`.
- Multiple simultaneous drivers beyond what the host Qt build ships.
- Thread-per-connection pooling (single-thread engine in v0.6).
- ORM or schema-migration layer.

---

## 2. Build changes

Add `Qt6::Sql` to `CMakeLists.txt`:

```cmake
find_package(Qt6 REQUIRED COMPONENTS Core Qml Network DBus Sql)
target_link_libraries(qorejs PRIVATE Qt6::Core Qt6::Qml Qt6::Network Qt6::DBus Qt6::Sql)
```

No new system dependencies: `libQt6Sql` is part of the standard Qt6
package split; `QSQLITE` driver is bundled. On Buildroot, add `qt6sql`
to the qorejs package `BR2_DEPENDS` list.

`ldd` will gain `libQt6Sql.so.6` — acceptable. Still no `libQt6Quick`,
no `libQt6Gui`.

New source files:

```
src/qt_bindings/js_sql_database.{h,cpp}
src/qt_bindings/js_sql_query.{h,cpp}
```

`QSqlError` and `QSqlRecord` are returned as plain JS objects (see §4) —
no wrapper file needed.

---

## 3. Connection naming and lifecycle

`QSqlDatabase::addDatabase(driver, connectionName)` is a static factory
that registers a named global connection. The default connection name is
`"qt_default_connection"`. If the user creates two `QSqlDatabase` objects
without an explicit name they'd collide.

**Decision**: auto-generate a unique connection name per `JsSqlDatabase`
instance using a monotonic counter:

```cpp
static std::atomic<int> s_connCounter{0};
// in ctor:
m_connName = QStringLiteral("qorejs_conn_%1").arg(s_connCounter.fetch_add(1));
m_db = QSqlDatabase::addDatabase(driver, m_connName);
```

Optionally, the JS constructor accepts an explicit name:
`new QSqlDatabase("QSQLITE", "myconn")` — lets scripts share a connection
between independently constructed query objects.

### Cleanup ordering

Each `JsSqlQuery` is **QObject-parented to its JsSqlDatabase** in the
constructor (`setParent(db)`). This guarantees Qt destroys all child
queries before the parent database, regardless of how V4's garbage
collector orders the JS-side objects.

### close() semantics — diverges from Qt slightly

`db.close()` does two things:

1. `QSqlDatabase::close()` — closes the underlying connection.
2. `QSqlDatabase::removeDatabase(m_connName)` — unregisters the
   connection from Qt's global registry, freeing the slot.

This is **more aggressive than Qt's `close()`** which only closes the
connection. We take this hit for ergonomics: scripts that open many
connections in a loop (e.g. one per worker iteration) would otherwise
leak registry entries until JS GC eventually runs the dtor. Document the
divergence clearly — the operation is irreversible: after `close()`, the
same `JsSqlDatabase` object must not be reopened (calling `open()` again
on it would need a fresh `addDatabase()`, which we deliberately don't
do). For "close-then-reopen" scripts, construct a new `QSqlDatabase`.

The C++ destructor also calls `removeDatabase` as a backstop, in case the
script didn't call `close()` explicitly.

### JsSqlQuery's connection reference

`JsSqlQuery` keeps a copy of the connection name and calls
`QSqlDatabase::database(m_connName)` lazily on each operation, rather
than holding a `QSqlDatabase` member (which would keep the connection
alive past the parent `JsSqlDatabase::close()` call).

---

## 4. JS API surface

### `QSqlDatabase`

```js
// Construction — both forms work, equivalent results
var db = new QSqlDatabase("QSQLITE");                  // ctor, auto-named
var db = new QSqlDatabase("QSQLITE", "myconn");        // ctor, named
var db = QSqlDatabase.addDatabase("QSQLITE");          // Qt-style factory
var db = QSqlDatabase.addDatabase("QSQLITE", "myconn");

// Setup (must be called before open())
db.setDatabaseName("/path/to/app.db");   // file path for SQLite
db.setHostName("localhost");             // for network drivers
db.setPort(5432);
db.setUserName("alice");
db.setPassword("secret");

// Lifecycle
var ok = db.open();          // returns bool
db.close();                  // closes AND unregisters (see §3) — irreversible
var isOpen = db.isOpen();    // bool
var isValid = db.isValid();  // bool (driver loaded + connection named)

// Transactions — all return bool (false on driver lacking support, or error)
var ok = db.transaction();
var ok = db.commit();
var ok = db.rollback();

// Error
var err = db.lastError();    // plain JS object: { type, text, driverText, nativeCode, isValid }

// Driver info
var driver = db.driverName();   // "QSQLITE", "QPSQL", etc.
var connName = db.connectionName();

// Static
QSqlDatabase.drivers();         // Array of available driver name strings
QSqlDatabase.isDriverAvailable("QSQLITE");  // bool
```

**`new` vs `addDatabase` rationale**: every other qorejs wrapper uses
`new`, so `new QSqlDatabase(...)` is idiomatic for the project. But Qt's
own API uses the `addDatabase` static factory, and CLAUDE.md commits us
to mirroring Qt. We offer both: `addDatabase` is a thin JS shim that
calls the constructor under the hood. Documentation can recommend
whichever feels more natural to the user.

### `QSqlQuery`

```js
// Construction — takes a QSqlDatabase JS object
var q = new QSqlQuery(db);

// Direct exec (no parameters)
var ok = q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, val TEXT)");

// Prepared statements
q.prepare("INSERT INTO t (val) VALUES (:val)");
q.bindValue(":val", "hello");
var ok = q.exec();

// Positional binding
q.prepare("SELECT * FROM t WHERE id = ?");
q.bindValue(0, 42);
var ok = q.exec();

// Iteration
var ok = q.exec("SELECT id, val FROM t");
while (q.next()) {
    var id  = q.value(0);       // by index
    var val = q.value("val");   // by column name
    var rec = q.record();       // plain JS object: { id: ..., val: ... }
}

// Navigation
q.first(); q.last(); q.previous(); q.seek(n);
var isValid = q.isValid();   // current row is valid
var isSelect = q.isSelect(); // was a SELECT
var isActive = q.isActive(); // query has been exec'd and not finished

// Result metadata
var n = q.size();               // rows (SELECT; -1 if driver can't report)
var n = q.numRowsAffected();    // INSERT/UPDATE/DELETE
var id = q.lastInsertId();      // last auto-increment id (JS number or string)

// Batch exec
q.prepare("INSERT INTO t (val) VALUES (?)");
q.addBindValue(["a", "b", "c"]);
q.execBatch();   // inserts all three rows

// Error
var err = q.lastError();   // same shape as db.lastError()

// Cleanup
q.finish();   // release cursor, keep query reusable
q.clear();    // reset to unexec'd state
```

### Error object shape

`lastError()` returns a plain JS object rather than a wrapper (no signals,
no mutation post-creation — a value type):

```js
{
    type: 0,              // QSqlError::ErrorType int (0=NoError,1=Connection,2=Statement,3=Transaction,4=UnknownError)
    text: "...",          // combined message
    driverText: "...",    // driver-level message
    nativeCode: "...",    // DB-native error code as string
    isValid: true         // false when there is no error
}
```

### `record()` object shape

`q.record()` returns a plain JS object with field names as keys and
current-row values as values:

```js
{ id: 1, val: "hello", created_at: <JS Date object> }
```

**Caveat — duplicate column names**: a query like
`SELECT a.id, b.id FROM a JOIN b ON ...` produces two columns both
named `id`; the second overwrites the first in the plain-object shape.
For queries with column-name collisions, use `q.value(0)` /
`q.value(1)` by index instead, or alias the columns
(`SELECT a.id AS aid, b.id AS bid`).

### Column type → JS value mapping

| QVariant type | JS value |
|---|---|
| `QString` | string |
| `int`, `qint64`, `qlonglong` | number (truncates silently above 2^53 — see below) |
| `double`, `float` | number |
| `bool` | boolean (on bind); usually number on read (SQLite has no real bool) |
| `QByteArray` | ArrayBuffer (BLOB columns — confirmed via spike) |
| `QDate`, `QTime`, `QDateTime` | JS `Date` object |
| `QVariant::isNull()` | `null` |

**Integer truncation**: `lastInsertId()` and large `INTEGER` columns are
returned as JS numbers, which are safe up to 2^53 (~9×10^15). This fits
all practical SQLite rowids and any reasonable counter, but truncates
silently for values above that threshold. Documented limitation;
scripts that store explicit 64-bit identifiers should use TEXT columns
or accept the precision loss. (BigInt may be worth revisiting if a
future Qt's V4 supports it.)

**Date columns**: SQLite has no native date type. Qt returns
`QVariant(QDateTime)` only when the column's declared affinity hints at
it (e.g. `TIMESTAMP`, `DATETIME`) AND the stored value is a
recognizable ISO string. For columns stored as plain TEXT, the value
comes back as a string and the script must call `new Date(str)` itself.
The `variantToJs` helper inspects the QVariant type and converts
`QDate`/`QTime`/`QDateTime` to a JS Date via epoch milliseconds.

---

## 5. Wrapper design

### `JsSqlDatabase`

```cpp
class JsSqlDatabase : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE JsSqlDatabase() = default;  // "QSQLITE", auto-name
    Q_INVOKABLE explicit JsSqlDatabase(const QString& driver);
    Q_INVOKABLE JsSqlDatabase(const QString& driver, const QString& connName);
    ~JsSqlDatabase();  // removeDatabase

    Q_INVOKABLE void setDatabaseName(const QString& name);
    Q_INVOKABLE void setHostName(const QString& host);
    Q_INVOKABLE void setPort(int port);
    Q_INVOKABLE void setUserName(const QString& user);
    Q_INVOKABLE void setPassword(const QString& pass);

    Q_INVOKABLE bool open();
    Q_INVOKABLE void close();
    Q_INVOKABLE bool isOpen() const;
    Q_INVOKABLE bool isValid() const;

    Q_INVOKABLE bool transaction();
    Q_INVOKABLE bool commit();
    Q_INVOKABLE bool rollback();

    Q_INVOKABLE QJSValue lastError() const;   // returns plain JS object
    Q_INVOKABLE QString driverName() const;
    Q_INVOKABLE QString connectionName() const;

    // Statics installed as JS properties by register_all.cpp (see §6)
    // QSqlDatabase::drivers() and QSqlDatabase::isDriverAvailable()

private:
    QString m_connName;
    bool m_closed = false;
    // Use QSqlDatabase::database(m_connName) each time rather than storing
    // a QSqlDatabase member — avoids lifetime coupling with close().
};

// addDatabase static factory — installed as a JS shim by register_all.cpp
// (see §6). Simply calls `new JsSqlDatabase(driver[, name])` and returns
// the resulting wrapper to JS.
```

### `JsSqlQuery`

```cpp
class JsSqlQuery : public QObject {
    Q_OBJECT
public:
    // Ctor parents this to `db` via setParent(db), so query is destroyed
    // before the parent database (matters for close() semantics in §3).
    Q_INVOKABLE explicit JsSqlQuery(JsSqlDatabase* db);

    Q_INVOKABLE bool exec(const QString& sql = QString());
    Q_INVOKABLE bool prepare(const QString& sql);
    Q_INVOKABLE void bindValue(const QJSValue& placeholder, const QJSValue& value);
    Q_INVOKABLE void addBindValue(const QJSValue& values);  // array → batch
    Q_INVOKABLE bool execBatch();

    Q_INVOKABLE bool next();
    Q_INVOKABLE bool previous();
    Q_INVOKABLE bool first();
    Q_INVOKABLE bool last();
    Q_INVOKABLE bool seek(int index);
    Q_INVOKABLE bool isValid() const;
    Q_INVOKABLE bool isSelect() const;
    Q_INVOKABLE bool isActive() const;

    Q_INVOKABLE QJSValue value(const QJSValue& indexOrName) const;
    Q_INVOKABLE QJSValue record() const;   // plain JS object

    Q_INVOKABLE int size() const;
    Q_INVOKABLE int numRowsAffected() const;
    Q_INVOKABLE QJSValue lastInsertId() const;

    Q_INVOKABLE QJSValue lastError() const;

    Q_INVOKABLE void finish();
    Q_INVOKABLE void clear();

private:
    QSqlQuery m_query;
    QJSEngine* m_engine = nullptr;   // for constructing return JS objects

    QJSValue errorToJs(const QSqlError& err) const;
    QVariant jsToVariant(const QJSValue& v) const;
    QJSValue variantToJs(const QVariant& v) const;
};
```

`m_engine` is obtained via `qjsEngine(this)` — available because
`JsSqlQuery` is a `QObject` parented to the engine.

### Value conversion

**Spike result (already proven — see `tests/test_arraybuffer_variant.js`)**:
V4 auto-converts `ArrayBuffer ↔ QVariant(QByteArray)` and most scalar
types `JS ↔ QVariant` correctly without any custom dispatch. The
helper functions become very thin:

```cpp
QVariant JsSqlQuery::jsToVariant(const QJSValue& v) const {
    if (v.isNull() || v.isUndefined()) return QVariant();   // SQL NULL
    return v.toVariant();   // V4 handles string/number/bool/ArrayBuffer/Date
}
```

`variantToJs` needs explicit handling for date types (to produce JS Date
objects) and an explicit NULL guard:

```cpp
QJSValue JsSqlQuery::variantToJs(const QVariant& v) const {
    if (!v.isValid() || v.isNull()) return QJSValue(QJSValue::NullValue);
    switch (v.typeId()) {
    case QMetaType::QDateTime: {
        auto dt = v.toDateTime();
        return m_engine->evaluate("new Date(" + QString::number(dt.toMSecsSinceEpoch()) + ")");
    }
    case QMetaType::QDate: {
        auto d = v.toDate();
        QDateTime dt(d, QTime(0,0), Qt::UTC);
        return m_engine->evaluate("new Date(" + QString::number(dt.toMSecsSinceEpoch()) + ")");
    }
    // QByteArray, QString, int, double, bool, qlonglong — let toScriptValue handle
    default:
        return m_engine->toScriptValue(v);
    }
}
```

For `qlonglong` outside the safe-integer range, `toScriptValue` will
truncate silently — accepted limitation per §4 column-type mapping.

---

## 6. Registration in `register_all.cpp`

```cpp
#include "js_sql_database.h"
#include "js_sql_query.h"
#include <QSqlDatabase>

// In registerQtBindings():
g.setProperty("QSqlDatabase", e.newQMetaObject(&JsSqlDatabase::staticMetaObject));
g.setProperty("QSqlQuery",    e.newQMetaObject(&JsSqlQuery::staticMetaObject));

// Static-like helpers on the constructor object. V4's static-Q_INVOKABLE
// dispatch through newQMetaObject() is unreliable (see QCryptographicHash.hash
// precedent), so install JS shims that call back into C++ via global helpers.
auto dbCtor = g.property("QSqlDatabase");

// addDatabase(driver, name?) — shim that constructs via `new`
dbCtor.setProperty("addDatabase", e.evaluate(
    "(function(driver, name) {"
    "  return name === undefined ? new QSqlDatabase(driver)"
    "                            : new QSqlDatabase(driver, name);"
    "})"
));

// drivers() / isDriverAvailable(name) — call into C++ helpers installed
// on the global object as __qorejs_sqlDrivers / __qorejs_sqlDriverAvailable.
dbCtor.setProperty("drivers", e.evaluate(
    "(function() { return __qorejs_sqlDrivers(); })"
));
dbCtor.setProperty("isDriverAvailable", e.evaluate(
    "(function(name) { return __qorejs_sqlDriverAvailable(name); })"
));
```

The `__qorejs_sql*` helpers are thin C++ lambdas installed on the global
object beforehand, following the `QCryptographicHash.hash` pattern in the
existing `register_all.cpp`.

---

## 7. Error handling

- `open()` failing: returns `false`; `db.lastError()` has details.
- `exec()` failing: returns `false`; `q.lastError()` has details.
- Passing a non-`JsSqlDatabase` object to `new QSqlQuery(db)`: call
  `engine.throwError(QJSValue::TypeError, "QSqlQuery: argument must be a QSqlDatabase")`.
- Using a query after its database has been closed: Qt returns an error
  on the next exec; surface it via `lastError()` as normal.
- Calling `q.value()` when `isValid()` is false: return `undefined`.
- `addBindValue` with a non-array: throw TypeError.

No exceptions cross the C++/JS boundary — all errors surface via return
values and `lastError()`, consistent with the rest of qorejs.

---

## 8. Test plan

### Unit tests (`tests/test_qsqldatabase.js`)

- `QSqlDatabase.drivers()` returns an array containing `"QSQLITE"`.
- `QSqlDatabase.isDriverAvailable("QSQLITE")` returns `true`.
- `new QSqlDatabase("QSQLITE")` — `isValid()` true before open.
- `QSqlDatabase.addDatabase("QSQLITE")` — equivalent to `new`; both
  produce open-able databases (covers the addDatabase shim).
- `setDatabaseName(":memory:")` + `open()` → `isOpen() === true`.
- `close()` → `isOpen() === false`.
- After `close()`, the connection name is no longer registered in Qt's
  registry (verify via a second `addDatabase` with the same name not
  conflicting — or via internal helper if exposed).
- `lastError().isValid` is false after a successful open.
- `open()` on a nonexistent directory path returns false and
  `lastError().isValid` is true.
- Two independent `new QSqlDatabase()` calls get distinct
  `connectionName()` values.
- `db.transaction()`, `db.commit()`, `db.rollback()` return bools.

### Unit tests (`tests/test_qsqlquery.js`)

- `CREATE TABLE` via `exec(sql)` returns true.
- `INSERT` via `exec(sql)` returns true; `numRowsAffected() === 1`.
- `lastInsertId()` returns the inserted rowid.
- `SELECT` with `exec(sql)`, iterate with `next()`, read `value(0)` and
  `value("col")`.
- `record()` returns a plain object with correct field names and values.
- `prepare` + `bindValue(":name", val)` + `exec()` — round-trip all
  scalar types: string, integer, real, null, boolean (stored as 0/1).
- Positional `?` binding via `bindValue(0, val)`.
- `execBatch()` with `addBindValue(["a","b","c"])` — verify 3 rows.
- BLOB round-trip: bind a `Uint8Array.buffer` to a BLOB column and
  read it back as an ArrayBuffer; byte-for-byte equality including
  `0x00` and `0xFF`. (Conversion path proven by
  `test_arraybuffer_variant.js`; this confirms it works specifically
  through `QSqlQuery::bindValue` + `value()`.)
- DATETIME column round-trip: bind a JS `Date`, read it back as a JS
  `Date`, verify `getTime()` equality (with declared column type
  `DATETIME`).
- Duplicate-column `record()` behavior: `SELECT 1 AS x, 2 AS x` —
  document and test the overwrite-with-last-value behavior;
  `value(0)`/`value(1)` access both correctly.
- `lastInsertId()` returns a JS number for typical autoincrement ids.
- `size()` on a SELECT after exec.
- `seek()`, `first()`, `last()`, `previous()` navigation.
- `finish()` then re-`exec()` on the same prepared query.
- Bad SQL → `exec()` returns false; `lastError().isValid` is true.
- Non-QSqlDatabase argument to `new QSqlQuery` throws TypeError.

### Integration test (`tests/test_sql_roundtrip.js`)

Full end-to-end with an in-memory SQLite database:

```js
var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(":memory:");
assert(db.open());

var q = new QSqlQuery(db);
q.exec("CREATE TABLE kv (key TEXT PRIMARY KEY, value TEXT)");

db.transaction();
["alpha","beta","gamma"].forEach(function(word, i) {
    q.prepare("INSERT INTO kv VALUES (:k, :v)");
    q.bindValue(":k", "key" + i);
    q.bindValue(":v", word);
    q.exec();
});
db.commit();

q.exec("SELECT key, value FROM kv ORDER BY key");
var rows = [];
while (q.next()) rows.push(q.record());
assert(rows.length === 3);
assert(rows[0].key === "key0" && rows[0].value === "alpha");

db.close();
exit(0);
```

### Example (`examples/sqlite-demo.js`)

A self-contained SQLite demo: create a table, insert rows, query and
print them, update one row, delete another, print final state, close.
Uses `:memory:` so no file is left behind.

### Example (`examples/sqlite-persist.js`)

Reads/writes a real file (`/tmp/qorejs_demo.db`) to demonstrate persistence
across two script runs: first run creates and populates; second run reads
back.

---

## 9. V4 quirks anticipated

**No new quirks expected** beyond those already documented. Specific things
to watch:

- `QSqlRecord::fieldName(i)` + `QSqlRecord::value(i)` loops return
  `QVariant` — use the existing `variantToJs` helper, including the NULL
  path (`QVariant::isNull()`).
- `lastInsertId()` returns a `QVariant` which may be `qlonglong` on
  SQLite — coerce to JS number (safe up to 2^53).
- `QStringList` from `QSqlDatabase::drivers()` has the isArray quirk
  (#10) — convert explicitly: iterate with index + length, push into a
  real `[]`.
- `JsSqlQuery` needs `m_engine` to build JS objects for `record()` and
  `lastError()` — obtain via `qjsEngine(this)`, not stored from outside.

---

## 10. Open questions

1. **Multiple connections with the same explicit name**: should
   `new QSqlDatabase(driver, "x")` followed by another
   `new QSqlDatabase(driver, "x")` reuse, warn, or error? Qt's
   `addDatabase` silently replaces the old one — surprising behavior to
   inherit. Lean: emit a `qWarning` on duplicate explicit name, but
   don't throw.

2. **SQLite WAL mode and file locking**: scripts on embedded targets may
   run multiple instances concurrently. WAL mode is much friendlier in
   that scenario. Consider enabling it by default for QSQLITE, or
   document how to enable it with `PRAGMA journal_mode=WAL`. Lean:
   document, don't auto-enable (WAL has its own constraints —
   journal file lifetime, atomic-rename semantics over NFS).

3. **Async wrapper**: Qt SQL is sync-only, but a long query on a slow
   network DB would block the event loop. A `Worker`-based pattern
   (run the query in a worker, `postMessage` the result back) is the
   correct answer for that use case. Document it in the example rather
   than building a bespoke async layer in v0.6.

4. **`SELECT` cursor reuse across `exec()`**: behavior when the same
   `QSqlQuery` runs a new statement before exhausting the previous
   result set. Qt resets — verify in tests.

---

## 11. Implementation order

1. `CMakeLists.txt` — add `Qt6::Sql`.
2. `js_sql_database.{h,cpp}` — implement, no statics yet.
3. `js_sql_query.{h,cpp}` — implement with full value conversion.
4. `register_all.cpp` — register both; install static shims.
5. `tests/test_qsqldatabase.js` — pass all.
6. `tests/test_qsqlquery.js` — pass all.
7. `tests/test_sql_roundtrip.js` — pass.
8. `examples/sqlite-demo.js`, `examples/sqlite-persist.js`.
9. Update `CLAUDE.md` — add to "Exposed surface", version → `0.6.0`,
   new files list, Buildroot `BR2_DEPENDS`.
10. Tag `v0.6`.
