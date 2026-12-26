#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringView>
#include <QVariantMap>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include "js-args.h"

// `QXmlStreamReader` / `QXmlStreamWriter` — streaming XML (Python
// `xml.etree` / ElementTree, Node `sax`/pull). QtCore only (NOT QtXml's DOM).
// The reader is a forward pull cursor the script drives in a loop; the writer
// appends to a backing QByteArray.
//
//   var r = new QXmlStreamReader("<root><a x='1'>hi</a></root>");
//   while (!r.atEnd()) {
//       r.readNext();
//       if (r.isStartElement() && r.name() === "a") {
//           var attrs = r.attributes();   // { x: "1" }
//       }
//       if (r.isCharacters()) r.text();   // "hi"
//   }
//   if (r.hasError()) throw r.errorString();
//
//   var w = new QXmlStreamWriter();
//   w.setAutoFormatting(true);
//   w.writeStartDocument();
//   w.writeStartElement("root");
//   w.writeAttribute("x", "1");
//   w.writeCharacters("hi");
//   w.writeEndElement();
//   w.writeEndDocument();
//   w.asString();                          // "<?xml ...?><root x=\"1\">hi</root>"
//
// `attributes()` returns a name→value map; a name with a prefix keeps it ("xlink:href"),
// only so it is unique in its element. The TokenType/Error enums are mirrored: the Qt
// classes are no QObjects, there is nothing to inherit them from.
class JsXmlStreamReader : public QObject {
    Q_OBJECT

public:
    // QXmlStreamReader::TokenType mirrored.
    enum TokenType {
        NoToken = QXmlStreamReader::NoToken,
        StartDocument = QXmlStreamReader::StartDocument,
        EndDocument = QXmlStreamReader::EndDocument,
        StartElement = QXmlStreamReader::StartElement,
        EndElement = QXmlStreamReader::EndElement,
        Characters = QXmlStreamReader::Characters,
        Comment = QXmlStreamReader::Comment,
        DTD = QXmlStreamReader::DTD,
        EntityReference = QXmlStreamReader::EntityReference,
        ProcessingInstruction = QXmlStreamReader::ProcessingInstruction,
    };
    Q_ENUM(TokenType)
    // QXmlStreamReader::Error mirrored.
    enum Error {
        NoError = QXmlStreamReader::NoError,
        UnexpectedElementError = QXmlStreamReader::UnexpectedElementError,
        PrematureEndOfDocumentError = QXmlStreamReader::PrematureEndOfDocumentError,
        NotWellFormedError = QXmlStreamReader::NotWellFormedError,
    };
    Q_ENUM(Error)

    Q_INVOKABLE JsXmlStreamReader() : QObject(nullptr) {}
    // Text, or bytes in the encoding the document names.
    Q_INVOKABLE explicit JsXmlStreamReader(const QJSValue& xml) : QObject(nullptr) {
        if (xml.isString())
            m_r.addData(xml.toString());
        else if (const auto bytes = bytesArg(this, xml))
            m_r.addData(*bytes);
    }

    // Advance. readNext() returns the new tokenType; readNextStartElement()
    // loops until a StartElement (true) or end/error (false).
    Q_INVOKABLE int readNext() { return static_cast<int>(m_r.readNext()); }
    Q_INVOKABLE bool readNextStartElement() { return m_r.readNextStartElement(); }
    // Reads from the current StartElement through its EndElement, returning the
    // concatenated text (convenience for `<a>text</a>`).
    Q_INVOKABLE QString readElementText() { return m_r.readElementText(); }

    Q_INVOKABLE int tokenType() const { return static_cast<int>(m_r.tokenType()); }
    Q_INVOKABLE QString name() const         { return m_r.name().toString(); }
    Q_INVOKABLE QString namespaceUri() const { return m_r.namespaceUri().toString(); }
    Q_INVOKABLE QString text() const         { return m_r.text().toString(); }
    Q_INVOKABLE QString processingInstructionTarget() const {
        return m_r.processingInstructionTarget().toString();
    }

    Q_INVOKABLE QVariantMap attributes() const {
        QVariantMap m;
        const auto attrs = m_r.attributes();
        for (const auto& a : attrs)
            m.insert(a.qualifiedName().toString(), a.value().toString());
        return m;
    }

    // Convenience predicates for readable pull loops.
    Q_INVOKABLE bool isStartDocument() const        { return m_r.isStartDocument(); }
    Q_INVOKABLE bool isEndDocument() const          { return m_r.isEndDocument(); }
    Q_INVOKABLE bool isStartElement() const         { return m_r.isStartElement(); }
    Q_INVOKABLE bool isEndElement() const           { return m_r.isEndElement(); }
    Q_INVOKABLE bool isCharacters() const           { return m_r.isCharacters(); }
    Q_INVOKABLE bool isComment() const              { return m_r.isComment(); }
    Q_INVOKABLE bool isDTD() const                  { return m_r.isDTD(); }
    Q_INVOKABLE bool isEntityReference() const      { return m_r.isEntityReference(); }
    Q_INVOKABLE bool isProcessingInstruction() const { return m_r.isProcessingInstruction(); }

    Q_INVOKABLE bool atEnd() const          { return m_r.atEnd(); }
    Q_INVOKABLE bool hasError() const       { return m_r.hasError(); }
    Q_INVOKABLE int error() const           { return static_cast<int>(m_r.error()); }
    Q_INVOKABLE QString errorString() const { return m_r.errorString(); }
    Q_INVOKABLE qint64 lineNumber() const   { return m_r.lineNumber(); }
    Q_INVOKABLE qint64 columnNumber() const { return m_r.columnNumber(); }

private:
    QXmlStreamReader m_r;
};

class JsXmlStreamWriter : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsXmlStreamWriter() : QObject(nullptr), m_w(&m_buf) {}

    Q_INVOKABLE void writeStartDocument()                       { m_w.writeStartDocument(); }
    Q_INVOKABLE void writeStartDocument(const QString& version) { m_w.writeStartDocument(version); }
    Q_INVOKABLE void writeEndDocument()                         { m_w.writeEndDocument(); }
    Q_INVOKABLE void writeStartElement(const QString& name)     { m_w.writeStartElement(name); }
    Q_INVOKABLE void writeEndElement()                          { m_w.writeEndElement(); }
    Q_INVOKABLE void writeAttribute(const QString& name, const QString& value) { m_w.writeAttribute(name, value); }
    Q_INVOKABLE void writeCharacters(const QString& text)       { m_w.writeCharacters(text); }
    Q_INVOKABLE void writeCDATA(const QString& text)            { m_w.writeCDATA(text); }
    Q_INVOKABLE void writeComment(const QString& text)          { m_w.writeComment(text); }
    Q_INVOKABLE void writeTextElement(const QString& name, const QString& text) { m_w.writeTextElement(name, text); }
    Q_INVOKABLE void writeProcessingInstruction(const QString& target, const QString& data) {
        m_w.writeProcessingInstruction(target, data);
    }
    Q_INVOKABLE void setAutoFormatting(bool on)                 { m_w.setAutoFormatting(on); }
    Q_INVOKABLE bool autoFormatting() const                     { return m_w.autoFormatting(); }

    Q_INVOKABLE QByteArray bytes() const   { return toScript(m_buf); }
    Q_INVOKABLE QString asString() const   { return QString::fromUtf8(m_buf); }

private:
    QByteArray m_buf;       // declared before m_w; m_w attaches to &m_buf
    QXmlStreamWriter m_w;
};
