#!/usr/bin/env qorejs
// Per-category leveled logging via the Log plugin. `console.log` still works
// unchanged (the handler chains to the stock routing); `Log` adds per-module
// categories and runtime gating on top.
//
//   Log.get(name)        -> a logger with .dbg/.inf/.wrn/.err
//   log.dbg(thunk)       -> lazy: thunk runs only if the category is debug-on
//   Log.setRules(rules)  -> QT_LOGGING_RULES-style, accumulated ("a.debug=true;b.info=false")
//   Log.fileBackend(p)   -> a FileBackend (append-mode) sink; register with Log.addBackend(fb)
//   fb.setFilter(cat,lvl)-> per-backend SECOND gate (independent of the source
//                          rules); cat may be a glob ("net.*" matches net.dns)

const net = Log.get('net');
const db  = Log.get('db');

net.inf('bringing up network layer');          // Info  -> stdout
net.wrn('retrying handshake, attempt', 2);     // Warning -> stderr

// db debug is off → the thunk is never evaluated (expensive() not called).
Log.setRules('db.debug=false');
db.dbg(() => 'skipped: ' + expensive());

// Flip it at runtime → now the thunk runs.
Log.setRules('db.debug=true');
db.dbg(() => 'connected to postgres://localhost');

// --- FileBackend with a WILDCARD per-backend filter (a second gate) ---
// The stderr chain still writes every record that passed the source gate; a
// FileBackend is an ADDITIONAL sink with its OWN filter. A glob key matches
// dotted sub-categories — `net.*` catches net.dns / net.tcp — so only wrn+
// from the net.* tree lands in the file, while `db` (no dot, no glob match)
// falls through to the backend default (dbg = accept everything). Exact keys
// always beat globs; among globs the most specific wins.
const logPath = '/tmp/qorejs-demo.log';
new QFile(logPath).remove();   // start clean (the FileBackend opens append-mode)
const fb = Log.fileBackend(logPath);
fb.setFilter('net.*', 'wrn');
Log.addBackend(fb);

const dns = Log.get('net.dns');
dns.inf('resolving hostA');        // inf < wrn → file skips it (stderr still shows)
dns.err('resolve timed out');      // err      → file + stderr
Log.get('db').inf('pool ready');   // no glob match → backend default → file keeps it

// The stderr/stdout chain above showed ALL THREE records. The file is the
// FILTERED view — only the net.* wrn+ line and the default-gated db line
// landed there (the net.dns inf was dropped). The FileBackend flushes per
// record, so after exit compare:
//
//   cat /tmp/qorejs-demo.log
//
// (We don't print the file from here: console.log itself routes through the
//  Log handler — its "log" category would land in the very file we're showing.)

exit(0);

function expensive() { return 'SHOULD-NOT-APPEAR'; }
