// Rung-5 device-state seam — CLIENT proxy codegen (plans/009-tui-remote.md §6.2/§6.3).
//
// Turns an InterfaceDesc (the `{t:"iface"}` frame, i.e. repl.interfaceOf output
// filtered to what the device actually exposes) into QML source for a proxy type,
// and materializes it as a loadable `State` module beside the relay singleton.
//
// Synthesized QML, NOT a dynamic QMetaObject: QMetaObjectBuilder is private Qt
// API, while QML-declared members DO land in the runtime metaobject (§5.2 probe),
// so codegen goes through the engine's front door.
//
// Pure string work — no I/O outside writeModule(), so the generator is testable
// without a device (tests/test-device-codegen.js).

var MODULE = "State";
// The name it had before (plans/033-wui-web-app.md §5.2). `import Device` finds the
// same types and the same `Remote`, also in a document that imports both.
var ALIAS = "Device";

// Raw metaobject type name -> QML property/parameter type. Deliberately the
// CLIENT's job: interfaceOf reports `QString`/`double`/`QVariant` because
// mapping to a QML keyword is a codegen concern (lib/qore-runtime/repl.h).
// qlonglong maps to `real`, not `int`: QML's int is 32-bit, while a double is
// exact to 2^53.
var TYPE_MAP = {
    bool: "bool",
    int: "int", uint: "int", short: "int", ushort: "int",
    char: "int", uchar: "int", long: "int", ulong: "int",
    qlonglong: "real", qulonglong: "real",
    double: "real", float: "real",
    QString: "string"
};

// Zero value per QML type — replaced by the device's dump right after connect.
var ZERO = { bool: "false", int: "0", real: "0", string: '""' };

var IDENT_RE = /^[A-Za-z_$][A-Za-z0-9_$]*$/;

// The descriptor comes from the PEER, and this file turns it into QML source,
// file names and lookup keys: none of it may be trusted to be what it claims.
// Member and parameter names go through usableName/argNames (an identifier or
// nothing), types through TYPE_MAP, free text into comments through
// commentText. The two values that land in source and paths as they are, the
// type name and the object id, are checked by the two functions below — here
// for the whole frame, and again where each is used.
function isTypeName(s) {            // `Remote` is the relay's own type
    return typeof s === "string" && /^[A-Z][A-Za-z0-9_]*$/.test(s) && s !== "Remote";
}
function isObjectId(n) {
    return typeof n === "number" && n >= 0 && Math.floor(n) === n;
}

// What makes an `iface` frame unusable, or "" when it is fine. Such a frame is
// refused whole, never repaired: a device that speaks the protocol does not
// send one. For the caller to check BEFORE it caches or generates anything.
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

// Text for a `//` comment. JSON.stringify leaves U+2028/U+2029 alone, and both
// end a comment line in JS and QML.
function commentText(s) {
    return JSON.stringify(String(s)).replace(/[\u2028\u2029]/g, " ");
}

// An enum-typed property arrives as a plain number on the wire; everything
// unrecognized (QVariant, QByteArray, an object type) degrades to `var`.
function qmlType(desc) {
    if (desc && desc.enumType) return "int";
    var t = desc && desc.type;
    // Own keys only: "constructor" is a member of every object.
    return Object.prototype.hasOwnProperty.call(TYPE_MAP, t) ? TYPE_MAP[t] : "var";
}

function cap(s) { return s.charAt(0).toUpperCase() + s.slice(1); }

function setterName(prop) { return "set" + cap(prop); }

// Names that parse as identifiers but cannot BE one here: JS/QML keywords, and
// the document-scope names the generated source itself uses. Emitting any of
// them is a syntax error in the module, and one bad member costs the whole UI
// (no module, no types, no document) — so such a member is dropped instead.
var RESERVED = {};
("break case catch class const continue debugger default delete do else enum " +
 "export extends false finally for function if import in instanceof new null " +
 "return super switch this throw true try typeof var void while with yield let " +
 "static await async " +                     // JS (reserved even where V4 lacks the feature)
 "property signal readonly alias pragma component required on as " +   // QML
 "id root Remote objectName")                // document scope: `id: root`, the relay singleton
    .split(" ").forEach(function (w) { RESERVED[w] = true; });

// Parameter names: moc drops them for C++ methods (repl.cpp), and QML `function`
// params survive but may be anything — fall back to a0/a1 for empty, reserved or
// non-identifier names so the emitted source always parses. Qt 6.8's type
// compiler segfaults on malformed QML instead of erroring, so a member that
// can't be emitted cleanly is dropped, never emitted half-formed. The fallback
// can itself collide with a real name (`f(a1, <unnamed>)`), so names are
// uniquified — a duplicate parameter is a syntax error too.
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

// Properties the proxy must NOT declare: QObject's own, document-internal
// conventions, keywords, and anything that isn't a plain identifier.
function usableName(n) {
    return !!n && IDENT_RE.test(n) && n.charAt(0) !== "_" && !RESERVED[n];
}

// The members of an interface a proxy can carry, and `claim` for the setters
// that come on top. ONE name space: a QML object cannot carry a property and a
// function of the same name, so every member competes for the same slot. Claim
// in declaration precedence — state, then signals, then methods, then generated
// setters — and drop (with a comment) whatever loses. Dropping a member degrades
// the proxy; emitting a duplicate would break the whole module. The local
// relay's bridge table is made from the same list: it must not name a member
// the proxy does not have.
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

// Generates the proxy type source. `iface` is the InterfaceDesc; `objectId` is
// the device-side object id the relay correlates frames on (0 in v1).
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

    // Streamed state. Declared WRITABLE even for a device-side `readonly`
    // property: the relay assigns it externally on every update, and read-only
    // is enforced device-side (the metaobject IS the ACL, §10.7).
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

    // Method call -> Promise, resolved by the correlated {t:"ret"} frame (§10.12).
    meths.forEach(function (m) {
        var names = argNames(m.args);
        out.push("    function " + m.name + "(" + names.join(", ") + ") { return Remote.call(" +
                 id + ", " + JSON.stringify(m.name) + ", [" + names.join(", ") + "]); }");
    });
    if (meths.length) out.push("");

    // Two-way write. An explicit setter, NOT a property binding: binding the
    // property would send a write for every streamed update and loop.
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
    // Recorded in the source (not thrown): the proxy is still usable, and the
    // operator needs to see WHICH member vanished when a binding reads undefined.
    members.dropped.forEach(function (d) { out.push("// dropped: " + d); });
    return out.join("\n") + "\n";
}

// `types` is [{name, source}] — one entry per proxy type.
function generateQmldir(types) {
    var out = ["module " + MODULE, "singleton Remote 1.0 Remote.qml"];
    types.forEach(function (t) { out.push(t.name + " 1.0 " + t.name + ".qml"); });
    return out.join("\n") + "\n";
}

// The other name: a qmldir that points at the files of the first. A QML type is its
// file, so it is the same type under both.
function generateAliasQmldir(types) {
    return generateQmldir(types).replace("module " + MODULE, "module " + ALIAS)
                                .replace(/ (\S+\.qml)$/gm, " ../" + MODULE + "/$1");
}

// Every failure throws: a half-written .qml surfaces downstream as a QML parse
// error, which reads like a codegen bug rather than a full disk. write() reports
// -1 outright; a short write (ENOSPC) reports the count and only errors when the
// buffer is pushed, so flush() before close() is what actually catches it.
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

// The module as { "State/<file>": text }, relative to the directory that goes
// on the import path. The relay singleton is the file beside this one, verbatim:
// it is hand-written (transport, not interface) and shared by every host.
// "Beside this one" is either lib/ (required from source, as the tests do) or
// ":/qorejs" (required out of the binary's resources): QFile reads both.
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

// Writes such a module under `root`, ready for addImportPath(root). (The hosts
// keep theirs in memory, see app/qorejs/memory-files.h; this is for looking at
// it, QOREJS_PROXY_DUMP, and for the tests.) Returns the module's directory.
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

// --- the LOCAL back ("one face, two backs", plans/027-wui-local-home.md §2/§4) ---

// The same projection serve-state puts on the wire, applied in-process: the
// streamable scalar properties, the non-`_` signals and methods. `device` is
// the live instance (only needed to settle `QVariant` properties by value —
// the declared type alone says nothing there, same reasoning as the wire
// filter in serve-state-host.js).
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

// The relay's per-type bridge table: the property names to mirror, and a
// signal-forwarding closure per signal with EXACT arity (quirk #3: a handler
// gets all args — forwarding `arguments` would work too, but exact formal
// params keep the emitted signal's signature honest). connectSignals returns
// the function that undoes it.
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

// The LOCAL module, in the form of moduleFiles(): the same generated proxies, a DeviceRoot.qml copy of the device document, the bridge
// table, and the local relay (device-local.qml) in place of the WebSocket one.
// The device copy keeps module imports (`import Qore`, …); file-relative
// imports in the source would not survive — the caller surfaces that rule.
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
