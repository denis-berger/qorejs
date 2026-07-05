#!/usr/bin/env qorejs
// Per-category leveled logging via the Log plugin. `console.log` still works
// unchanged (the handler chains to the stock routing); `Log` adds per-module
// categories and runtime gating on top.
//
//   Log.get(name)        -> a logger with .dbg/.inf/.wrn/.err
//   log.dbg(thunk)       -> lazy: thunk runs only if the category is debug-on
//   Log.setRules(rules)  -> QT_LOGGING_RULES-style, accumulated ("a.debug=true;b.info=false")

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

exit(0);

function expensive() { return 'SHOULD-NOT-APPEAR'; }
