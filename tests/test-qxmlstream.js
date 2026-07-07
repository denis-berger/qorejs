#!/usr/bin/env qorejs
// QXmlStreamReader/Writer — streaming XML (Python xml.etree, pull parser).
// QtCore only.
var t = require("../lib/test");

var XML = "<root x=\"1\"><item>apple</item><item>banana</item></root>";

// Parse XML into a JS object via a pull loop, the canonical use.
function parse(xml) {
    var r = new QXmlStreamReader(xml);
    var root = null, stack = [];
    while (!r.atEnd()) {
        r.readNext();
        if (r.hasError()) throw r.errorString();
        if (r.isStartElement()) {
            var node = { name: r.name(), attrs: r.attributes(), text: "", items: [] };
            if (stack.length) stack[stack.length - 1].items.push(node);
            else root = node;
            stack.push(node);
        } else if (r.isCharacters() && stack.length && r.text().trim().length) {
            stack[stack.length - 1].text = r.text().trim();
        } else if (r.isEndElement()) {
            stack.pop();
        }
    }
    return root;
}

t.run("QXmlStreamReader: pull-loop parse", function () {
    var root = parse(XML);
    t.equal(root.name, "root", "root element name");
    t.equal(root.attrs.x, "1", "root attribute");
    t.equal(root.items.length, 2, "two item children");
    t.equal(root.items[0].text, "apple", "first item text");
    t.equal(root.items[1].text, "banana", "second item text");
});

t.run("QXmlStreamReader: tokenType + enum mirror (quirk #1)", function () {
    var r = new QXmlStreamReader("<a/>");
    // The mirror copies Qt6's ACTUAL enum values (non-contiguous: NoToken=0,
    // StartDocument=2, StartElement=4, ...) — don't hardcode ints; assert the
    // mirror is self-consistent with tokenType().
    t.equal(r.tokenType(), QXmlStreamReader.NoToken, "NoToken before readNext");
    r.readNext(); // StartDocument
    r.readNext(); // StartElement <a/>
    t.equal(r.isStartElement(), true, "reached <a/> start");
    t.equal(r.tokenType(), QXmlStreamReader.StartElement, "tokenType matches StartElement enum");
    t.equal(r.name(), "a", "name a");
});

t.run("QXmlStreamReader: QByteArray ctor (quirk #11 overload)", function () {
    // "<a/>" as ASCII bytes → ArrayBuffer → QByteArray ctor (vs QString ctor).
    var bytes = new Uint8Array([60, 97, 47, 62]).buffer;
    var r = new QXmlStreamReader(bytes);
    r.readNext();
    r.readNext();
    t.equal(r.isStartElement(), true, "byte ctor parses");
    t.equal(r.name(), "a", "byte ctor name");
});

t.run("QXmlStreamReader: malformed XML reports error", function () {
    var r = new QXmlStreamReader("<a><b></a>"); // mismatched close
    while (!r.atEnd()) r.readNext();
    t.equal(r.hasError(), true, "hasError");
    t.ok(r.errorString().length > 0, "non-empty errorString");
    t.notEqual(r.error(), QXmlStreamReader.NoError, "error != NoError");
});

t.run("QXmlStreamReader: readNextStartElement", function () {
    var r = new QXmlStreamReader("<a><b>1</b><c>2</c></a>");
    t.equal(r.readNextStartElement(), true, "enter <a>");
    t.equal(r.name(), "a", "at a");
    t.equal(r.readNextStartElement(), true, "enter <b>");
    t.equal(r.name(), "b", "at b");
    t.equal(r.readElementText(), "1", "readElementText reads <b> content");
});

t.run("QXmlStreamWriter: build + round-trip through reader", function () {
    var w = new QXmlStreamWriter();
    w.writeStartDocument();
    w.writeStartElement("root");
    w.writeAttribute("x", "1");
    w.writeTextElement("item", "apple");
    w.writeEndElement();
    w.writeEndDocument();

    var out = w.asString();
    t.ok(out.indexOf("<root") >= 0, "output has <root");
    t.ok(out.indexOf("apple") >= 0, "output has apple");

    // Re-parse what we wrote.
    var r = new QXmlStreamReader(out);
    var sawApple = false, rootX = null;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement() && r.name() === "root") rootX = r.attributes().x;
        if (r.isCharacters() && r.text().trim() === "apple") sawApple = true;
    }
    t.equal(r.hasError(), false, "round-trip is well-formed");
    t.equal(rootX, "1", "root attr survives round-trip");
    t.equal(sawApple, true, "item text survives round-trip");
});

t.run("QXmlStreamWriter: bytes() is UTF-8 ArrayBuffer", function () {
    var w = new QXmlStreamWriter();
    w.writeTextElement("e", "café"); // é = 2 UTF-8 bytes
    var bytes = w.bytes();
    t.ok(bytes instanceof ArrayBuffer, "bytes() returns ArrayBuffer");
    // '<e>café</e>': count includes the multi-byte é.
    t.ok(new Uint8Array(bytes).length > "<e>caf</e>".length, "UTF-8 multi-byte present");
});

t.summary();
