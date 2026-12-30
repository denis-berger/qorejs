#!/usr/bin/env qorejs
// Log: loggers by category, with levels that change at run time. console.log works as ever.
//
//   Log.get(name)          a logger with .dbg/.inf/.wrn/.err
//   log.dbg(function)      runs it only if the category has debug on
//   Log.setRules(rules)    "a.debug=true;b.info=false", added to those before
//   Log.fileBackend(path)  a file, for Log.addBackend(fb)
//   fb.setFilter(cat, lvl) what this backend takes of what has passed the rules

const net = Log.get('net');
const db  = Log.get('db');

net.inf('bringing up network layer');          // Info  -> stdout
net.wrn('retrying handshake, attempt', 2);     // Warning -> stderr

// db has debug off: the function does not run.
Log.setRules('db.debug=false');
db.dbg(() => 'skipped: ' + expensive());

Log.setRules('db.debug=true');
db.dbg(() => 'connected to postgres://localhost');

// --- A file with a filter of its own ---
// What passes the rules is on stderr as before. "net.*" is for net.dns and net.tcp; `db` matches
// nothing and gets the default, everything. A name goes before a pattern, a longer pattern
// before a shorter one.
const logPath = '/tmp/qorejs-demo.log';
new QFile(logPath).remove();   // start clean (the FileBackend opens append-mode)
const fb = Log.fileBackend(logPath);
fb.setFilter('net.*', 'wrn');
Log.addBackend(fb);

const dns = Log.get('net.dns');
dns.inf('resolving hostA');        // inf < wrn → file skips it (stderr still shows)
dns.err('resolve timed out');      // err      → file + stderr
Log.get('db').inf('pool ready');   // no glob match → backend default → file keeps it

// All three are on stderr; the file has the second and the third:
//
//   cat /tmp/qorejs-demo.log
//
// Not from here: console.log is a log record as well, and would be in that file.

exit(0);

function expensive() { return 'SHOULD-NOT-APPEAR'; }
