// The `State` module of a client: QML types made from the interface of a device (the
// {t:"iface"} frame, from repl.interfaceOf()), and the relay beside them
// (docs/tui/15-device-state.md, plans/009-tui-remote.md §6).
//
// It is QML source and no dynamic QMetaObject: QMetaObjectBuilder is private in Qt.

var MODULE = "State";
// The older name: `import Device` has the same types and the same `Remote`.
var ALIAS = "Device";

// From the names of the metaobject to QML types. qlonglong is `real`: an int of QML has 32
// bits, a double is exact to 2^53.
var TYPE_MAP = {
    bool: "bool",
    int: "int", uint: "int", short: "int", ushort: "int",
    char: "int", uchar: "int", long: "int", ulong: "int",
    qlonglong: "real", qulonglong: "real",
    double: "real", float: "real",
    QString: "string"
};

// Until the device has sent its values, right after the connect.
var ZERO = { bool: "false", int: "0", real: "0", string: '""' };

var IDENT_RE = /^[A-Za-z_$][A-Za-z0-9_$]*$/;

// The interface comes from the peer and becomes QML source, file names and keys: nothing in it
// is trusted. Names of members and parameters go through usableName() and argNames(), types
// through TYPE_MAP, text in comments through commentText(). The name of the type and the id of
// the object are checked here, for the whole frame, and again where they are used.
function isTypeName(s) {            // `Remote` is the relay's own type
    return typeof s === "string" && /^[A-Z][A-Za-z0-9_]*$/.test(s) && s !== "Remote";
}
function isObjectId(n) {
    return typeof n === "number" && n >= 0 && Math.floor(n) === n;
}

// Why an `iface` frame cannot be used, or "". It is refused as a whole. To be asked before
// anything is kept or made from it.
function frameError(f) {
    if (!f || typeof f !== "object") return "not an object";
    if (f.name && !isTypeName(f.name))
        return "type name " + JSON.stringify(f.name) + " (want a QML type name; a device sets it with objectName)";
    if (f.id !== undefined && !isObjectId(f.id)) return "the object id is not a number";
    var d = f.iface;
    if (!d || typeof d !== "object") return "no interface";
    function named(m) { return !!m && typeof m === "object" && typeof m.name === "string"; }
    function list(v, ok) { return v === undefined || (Array.isArray(v) && v.every(ok)); }
    function callable(m) { return named(m) && list(m.args, named); }
    if (!list(d.properties, named)) return "malformed properties";
    if (!list(d.signals, callable)) return "malformed signals";
    if (!list(d.methods, callable)) return "malformed methods";
    return "";
}

// Text for a `//` comment. JSON.stringify() lets U+2028 and U+2029 through, and both end one.
function commentText(s) {
    return JSON.stringify(String(s)).replace(/[\u2028\u2029]/g, " ");
}

// An enum comes as a number. What is not in the table (QVariant, QByteArray, an object) is `var`.
function qmlType(desc) {
    if (desc && desc.enumType) return "int";
    var t = desc && desc.type;
    // Own keys only: "constructor" is a member of every object.
    return Object.prototype.hasOwnProperty.call(TYPE_MAP, t) ? TYPE_MAP[t] : "var";
}

function cap(s) { return s.charAt(0).toUpperCase() + s.slice(1); }

function setterName(prop) { return "set" + cap(prop); }

// Keywords, and the names that the generated source uses itself. One of them as a member would
// be a syntax error, and the whole module would be lost: the member is left out.
var RESERVED = {};
("break case catch class const continue debugger default delete do else enum " +
 "export extends false finally for function if import in instanceof new null " +
 "return super switch this throw true try typeof var void while with yield let " +
 "static await async " +                     // JS (reserved even where V4 lacks the feature)
 "property signal readonly alias pragma component required on as " +   // QML
 "id root Remote objectName")                // document scope: `id: root`, the relay singleton
    .split(" ").forEach(function (w) { RESERVED[w] = true; });

// Names for the parameters: moc has none for a C++ method, and what is there may be a keyword.
// Then it is a0, a1, and never the same twice. This has to be right: on malformed QML the type
// compiler of Qt 6.8 crashes.
function argNames(args) {
    var seen = {};
    return (args || []).map(function (a, i) {
        var n = a && a.name;
        if (!n || !IDENT_RE.test(n) || RESERVED[n]) n = "a" + i;
        while (seen[n]) n = n + "_";
        seen[n] = true;
        return n;
    });
}

function usableName(n) {
    return !!n && IDENT_RE.test(n) && n.charAt(0) !== "_" && !RESERVED[n];
}

// The members that a proxy can have. In a QML object a property, a signal and a function share
// one name space: the first one gets the name, in the order state, signals, methods, setters
// (`claim`); the others are left out, with a comment. The local relay's table is made from the
// same list, so it names nothing that the proxy does not have.
function claimMembers(iface) {
    var taken = {};
    var dropped = [];
    function claim(kind, n) {
        if (!usableName(n)) {
            dropped.push(kind + " " + commentText(n) + ": not a usable QML member name");
            return false;
        }
        if (taken[n]) {
            dropped.push(kind + " " + JSON.stringify(n) + ": the name is already declared");
            return false;
        }
        taken[n] = true;
        return true;
    }
    return {
        properties: (iface.properties || []).filter(function (p) { return claim("property", p.name); }),
        signals: (iface.signals || []).filter(function (s) { return claim("signal", s.name); }),
        methods: (iface.methods || []).filter(function (m) { return claim("method", m.name); }),
        claim: claim, dropped: dropped
    };
}

// `objectId`: the device's number of the object, in every frame about it (0 for now).
function generateType(name, iface, objectId) {
    var id = objectId || 0;
    if (!isObjectId(id)) throw new TypeError("generateType: the object id is not a number");

    var members = claimMembers(iface);
    var props = members.properties, sigs = members.signals, meths = members.methods;

    var out = [];
    out.push("// GENERATED by lib/device-proxy.js — do not edit.");
    out.push("// Proxy for device type " + commentText(iface.typeName || name) +
             " (object id " + id + ").");
    out.push("import QtQml");
    out.push("import " + MODULE);
    out.push("");
    out.push("QtObject {");
    out.push("    id: root");
    out.push("");

    // Writable, also what is read-only on the device: the relay writes it. The device refuses.
    props.forEach(function (p) {
        var t = qmlType(p);
        var zero = ZERO[t];
        out.push("    property " + t + " " + p.name + (zero ? ": " + zero : "") +
                 (p.writable ? "" : "   // readonly on the device"));
    });
    if (props.length) out.push("");

    sigs.forEach(function (s) {
        var names = argNames(s.args);
        var params = (s.args || []).map(function (a, i) {
            return qmlType(a) + " " + names[i];
        });
        out.push("    signal " + s.name + "(" + params.join(", ") + ")");
    });
    if (sigs.length) out.push("");

    meths.forEach(function (m) {
        var names = argNames(m.args);
        out.push("    function " + m.name + "(" + names.join(", ") + ") { return Remote.call(" +
                 id + ", " + JSON.stringify(m.name) + ", [" + names.join(", ") + "]); }");
    });
    if (meths.length) out.push("");

    // A setter: with a binding every value from the device would be sent back.
    props.forEach(function (p) {
        if (!p.writable) return;
        var fn = setterName(p.name);
        if (!members.claim("setter", fn)) {
            out.push("    // " + fn + "() not generated: the name is already declared");
            return;
        }
        out.push("    function " + fn + "(v) { Remote.setProp(" + id + ", " +
                 JSON.stringify(p.name) + ", v); }");
    });
    if (props.length) out.push("");

    out.push("    Component.onCompleted: Remote.register(" + id + ", root)");
    out.push("    Component.onDestruction: Remote.unregister(" + id + ", root)");
    out.push("}");
    // To be seen by who wonders why a binding is undefined.
    members.dropped.forEach(function (d) { out.push("// dropped: " + d); });
    return out.join("\n") + "\n";
}

// `types`: [{name, source}]
function generateQmldir(types) {
    var out = ["module " + MODULE, "singleton Remote 1.0 Remote.qml"];
    types.forEach(function (t) { out.push(t.name + " 1.0 " + t.name + ".qml"); });
    return out.join("\n") + "\n";
}

// A QML type is its file: a qmldir that names the same files has the same types.
function generateAliasQmldir(types) {
    return generateQmldir(types).replace("module " + MODULE, "module " + ALIAS)
                                .replace(/ (\S+\.qml)$/gm, " ../" + MODULE + "/$1");
}

// Throws when the file is not complete: half a .qml would look like a mistake of the generator.
// On a full disk write() may take a part, and the error comes with flush().
function writeFile(path, text) {
    var f = new QFile(path);
    if (!f.open(QIODevice.WriteOnly | QIODevice.Truncate))
        throw new Error("cannot write " + path + ": " + f.errorString());
    var n = f.write(text);
    var flushed = f.flush();
    var err = f.errorString();
    f.close();
    if (n < 0 || !flushed)
        throw new Error("cannot write " + path + ": " + err);
}

function readFile(path) {
    var f = new QFile(path);
    if (!f.open(QIODevice.ReadOnly))
        throw new Error("cannot read " + path + ": " + f.errorString());
    var text = f.readAll().toString();
    f.close();
    return text;
}

// { "State/<file>": text }. The relay is the file beside this one, in lib/ or in the resources
// of the binary (":/qorejs").
function moduleFiles(types) {
    var files = {};
    types.forEach(function (t) {
        if (!isTypeName(t.name))
            throw new TypeError("writeModule: not a type name: " + JSON.stringify(t.name));
        files[MODULE + "/" + t.name + ".qml"] = t.source;
    });
    files[MODULE + "/qmldir"] = generateQmldir(types);
    files[ALIAS + "/qmldir"] = generateAliasQmldir(types);
    files[MODULE + "/Remote.qml"] = readFile(__dirname + "/device-remote.qml");
    return files;
}

// The same as files, for the tests and for QOREJS_PROXY_DUMP: the hosts keep theirs in memory
// (app/qorejs/memory-files.h). Returns the folder of the module.
function writeFiles(root, files) {
    [MODULE, ALIAS].forEach(function (name) {
        if (!Fs.mkpath(root + "/" + name))
            throw new Error("cannot create " + root + "/" + name);
    });
    Object.keys(files).forEach(function (name) {
        var path = root + "/" + name;
        Fs.remove(path);                    // it may be read-only
        writeFile(path, files[name]);
    });
    return root + "/" + MODULE;
}

function writeModule(root, types) { return writeFiles(root, moduleFiles(types)); }

// --- the device in the same engine (lib/device-local.qml) ---------------------

// What serve-state would send of it. `device` is needed for QVariant properties: only the value
// tells whether they can be sent.
function localInterface(iface, device) {
    var WIRE_TYPES = {
        bool: 1, int: 1, uint: 1, short: 1, ushort: 1, char: 1, uchar: 1,
        long: 1, ulong: 1, qlonglong: 1, qulonglong: 1, double: 1, float: 1,
        QString: 1
    };
    function isScalar(v) { var t = typeof v; return t === "string" || t === "number" || t === "boolean"; }
    function internal(m) { return m.name.charAt(0) === "_"; }
    function bridgeable(p) {
        if (internal(p)) return false;
        if (WIRE_TYPES[p.type] || p.enumType) return true;
        return p.type === "QVariant" && isScalar(device[p.name]);
    }
    return {
        typeName: iface.typeName,
        properties: (iface.properties || []).filter(bridgeable),
        signals: (iface.signals || []).filter(function (s) { return !internal(s); }),
        methods: (iface.methods || []).filter(function (m) { return !internal(m); }),
        enums: iface.enums
    };
}

// bridge.js: the names of the properties, and connectSignals(), which returns the function that
// undoes it. Each signal has a function with as many parameters as it has.
function generateBridge(iface) {
    var members = claimMembers(iface);
    var out = ["// GENERATED by lib/device-proxy.js — the local relay's bridge table.",
               ".pragma library", ""];
    out.push("var PROPS = " + JSON.stringify(
        members.properties.map(function (p) { return p.name; })) + ";");
    out.push("");
    out.push("function connectSignals(dev, proxy) {");
    out.push("    var on = {};");
    members.signals.forEach(function (s) {
        var names = argNames(s.args);
        out.push("    on." + s.name + " = function (" + names.join(", ") + ") {");
        out.push("        proxy." + s.name + "(" + names.join(", ") + ");");
        out.push("    };");
    });
    out.push("    for (var s in on) dev[s].connect(on[s]);");
    out.push("    return function () { for (var s in on) dev[s].disconnect(on[s]); };");
    out.push("}");
    return out.join("\n") + "\n";
}

// The files as in moduleFiles(), with the local relay, bridge.js and a copy of the device
// document. That one keeps its module imports; files beside it are not found.
function localModuleFiles(types, devicePath, iface) {
    var files = moduleFiles(types);
    files[MODULE + "/Remote.qml"] = readFile(__dirname + "/device-local.qml");
    files[MODULE + "/bridge.js"] = generateBridge(iface);
    files[MODULE + "/DeviceRoot.qml"] = readFile(devicePath);
    files[MODULE + "/qmldir"] += "DeviceRoot 1.0 DeviceRoot.qml\n";
    return files;
}

function writeLocalModule(root, types, devicePath, iface) {
    return writeFiles(root, localModuleFiles(types, devicePath, iface));
}

module.exports = {
    MODULE: MODULE,
    frameError: frameError,
    qmlType: qmlType,
    setterName: setterName,
    generateType: generateType,
    writeFile: writeFile,
    generateQmldir: generateQmldir,
    moduleFiles: moduleFiles,
    writeModule: writeModule,
    localInterface: localInterface,
    generateBridge: generateBridge,
    localModuleFiles: localModuleFiles,
    writeLocalModule: writeLocalModule
};
