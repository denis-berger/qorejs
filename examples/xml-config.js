#!/usr/bin/env qorejs
// Parse → modify → rewrite an XML config with the streaming reader/writer.
// Showcases: QXmlStreamReader / QXmlStreamWriter (Tier-2 #11) — pull-loop
//            parse into a JS object, edit, serialize back out.
//
//   qorejs examples/xml-config.js

// A toy device config (could be read from a file with QFile instead).
var xml =
    '<device name="rpi-cm4">' +
    '  <network iface="eth0" mode="dhcp"/>' +
    '  <telemetry interval="30" enabled="true"/>' +
    '  <log level="inf" dest="file"/>' +
    '</device>';

// --- Parse: pull the element tree into a flat list of nodes, each carrying
// its depth (ancestor count) so serialize() can rebuild the nesting. Each
// <log level="inf" dest="file"/> becomes { tag:"log", attrs:{...}, text:"", depth:N }.
// NOTE: attrs is a QVariantMap (sorted by key), so attribute ORDER is not
// preserved across the round-trip — semantically attributes are unordered.
function parse(xml) {
    var r = new QXmlStreamReader(xml);
    var nodes = [], stack = [];
    while (!r.atEnd()) {
        r.readNext();
        if (r.hasError()) throw "parse error: " + r.errorString();
        if (r.isStartElement()) {
            var node = { tag: r.name(), attrs: r.attributes(), text: "",
                         depth: stack.length };
            nodes.push(node);
            stack.push(node);
        } else if (r.isCharacters() && stack.length && r.text().trim().length) {
            stack[stack.length - 1].text = r.text().trim();
        } else if (r.isEndElement()) {
            stack.pop();
        }
    }
    return nodes;
}

// --- Rewrite: stream the structure back out as XML. Walks the flat node
// list in document order; emit() consumes each node's subtree (all following
// nodes at greater depth) before closing it, so nesting is rebuilt for
// arbitrary depth — not just the toy's flat children.
function serialize(nodes) {
    var w = new QXmlStreamWriter();
    w.setAutoFormatting(true);
    w.writeStartDocument();
    var i = 0;
    function emit() {
        var n = nodes[i++];
        w.writeStartElement(n.tag);
        var keys = Object.keys(n.attrs);
        for (var k = 0; k < keys.length; ++k)
            w.writeAttribute(keys[k], n.attrs[keys[k]]);
        if (n.text.length) w.writeCharacters(n.text);
        // Emit children: following nodes whose depth exceeds this one's,
        // until depth returns to this level (handled by the recursion).
        while (i < nodes.length && nodes[i].depth > n.depth) emit();
        w.writeEndElement();
    }
    if (nodes.length) emit();
    w.writeEndDocument();
    return w.asString();
}

var config = parse(xml);
console.log("parsed " + config.length + " elements");

// --- Modify: bump telemetry interval to 60, flip log level to dbg.
for (var i = 0; i < config.length; ++i) {
    if (config[i].tag === "telemetry") config[i].attrs.interval = "60";
    if (config[i].tag === "log")       config[i].attrs.level = "dbg";
}

console.log("");
console.log(serialize(config));
exit(0);
