#!/usr/bin/env qorejs
// Read and write persistent settings using QSettings (INI format).
// The settings file lives at ~/.config/qorejs-demo.ini

var home = QStandardPaths.writableLocation(QStandardPaths.HomeLocation);
var iniPath = home + "/.config/qorejs-demo.ini";

var s = new QSettings(iniPath, QSettings.IniFormat);

// Read the visit counter, increment it, write back.
var visits = s.value("stats/visits", 0);
visits = parseInt(visits) + 1;
s.setValue("stats/visits", visits);
s.setValue("stats/lastRun", Qt.formatDateTime(new Date(), "yyyy-MM-dd hh:mm:ss"));
s.sync();

// Read server config with defaults.
s.beginGroup("server");
var host = s.value("host", "localhost");
var port = s.value("port", 8080);
s.endGroup();

console.log("Settings file:", s.fileName());
console.log("Visit:", visits);
console.log("Server:", host + ":" + port);
console.log("Keys:", s.allKeys().length, "total");

exit(0);
