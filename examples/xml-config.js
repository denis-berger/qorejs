#!/usr/bin/env qorejs
// Reads XML into objects, changes them and writes them back, with QXmlStreamReader and
// QXmlStreamWriter.
//
//   qorejs examples/xml-config.js

var xml =
    '<device name="rpi-cm4">' +
    '  <network iface="eth0" mode="dhcp"/>' +
    '  <telemetry interval="30" enabled="true"/>' +
    '  <log level="inf" dest="file"/>' +
    '</device>';

// --- Read: a flat list of { tag, attrs, text, depth }; the depth says what is inside of what.
// `attrs` is sorted by name, so the order of the attributes is not kept.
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

// --- Write: a node, then all that follow it with a greater depth, which are inside of it.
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
        while (i < nodes.length && nodes[i].depth > n.depth) emit();
        w.writeEndElement();
    }
    if (nodes.length) emit();
    w.writeEndDocument();
    return w.asString();
}

var config = parse(xml);
console.log("parsed " + config.length + " elements");

// --- Change
for (var i = 0; i < config.length; ++i) {
    if (config[i].tag === "telemetry") config[i].attrs.interval = "60";
    if (config[i].tag === "log")       config[i].attrs.level = "dbg";
}

console.log("");
console.log(serialize(config));
exit(0);
