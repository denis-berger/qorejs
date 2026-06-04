#!/usr/bin/env qorejs
// Free utilities that come with QQmlEngine's `Qt` namespace — no qorejs
// wrappers needed.
console.log("now:      ", Qt.formatDateTime(new Date(), "yyyy-MM-dd hh:mm:ss"));
console.log("md5(hi):  ", Qt.md5("hi"));
console.log("base64:   ", Qt.btoa("hello, qorejs"));
console.log("decoded:  ", Qt.atob(Qt.btoa("hello, qorejs")));
console.log("os:       ", Qt.platform.os);
console.log("locale:   ", Qt.locale().name);

// Qt.callLater runs the callback on the next event-loop iteration —
// useful for breaking out of a deep call stack without setTimeout(0).
Qt.callLater(() => { console.log("(callLater fired)"); exit(0); });
