#include "wui-html.h"

#include <QHash>
#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace wuihtml {

QString escape(const QString& text)
{
    return text.toHtmlEscaped();
}

bool validName(const QString& name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z][A-Za-z0-9_:.-]*$"));
    return re.match(name).hasMatch();
}

bool isVoid(const QString& tag)
{
    static const QSet<QString> v{"area", "base", "br", "col", "embed", "hr", "img", "input",
                                 "link", "meta", "source", "track", "wbr"};
    return v.contains(tag.toLower());
}

bool isRawText(const QString& tag)
{
    static const QSet<QString> r{"script", "style", "xmp", "iframe", "noembed", "noframes",
                                 "noscript", "plaintext", "template", "title"};
    return r.contains(tag.toLower());
}

namespace {

const QSet<QString>& inlineTags()
{
    static const QSet<QString> s{"a", "abbr", "b", "br", "cite", "code", "del", "em", "i",
                                 "ins", "kbd", "mark", "q", "s", "small", "span", "strong",
                                 "sub", "sup", "u", "wbr"};
    return s;
}

const QSet<QString>& dropTags()
{
    static const QSet<QString> s{"script", "style", "template", "iframe", "object", "embed",
                                 "svg", "math", "textarea", "title", "noscript", "select"};
    return s;
}

QString decode(const QString& t)
{
    static const QRegularExpression re(QStringLiteral("&(#x[0-9a-f]+|#[0-9]+|[a-z]+);"),
                                       QRegularExpression::CaseInsensitiveOption);
    QString out;
    qsizetype last = 0;
    auto it = re.globalMatch(t);
    while (it.hasNext()) {
        const auto m = it.next();
        out += t.mid(last, m.capturedStart() - last);
        last = m.capturedEnd();
        const QString e = m.captured(1);
        QString rep = m.captured(0);
        if (e.startsWith(u'#')) {
            bool ok = false;
            const bool hex = e.size() > 1 && (e.at(1) == u'x' || e.at(1) == u'X');
            const uint c = hex ? e.mid(2).toUInt(&ok, 16) : e.mid(1).toUInt(&ok, 10);
            if (ok && c > 0 && c < 0x110000) {
                const char32_t cp = c;
                rep = QString::fromUcs4(&cp, 1);
            }
        } else {
            const QString k = e.toLower();
            if (k == "amp") rep = "&";
            else if (k == "lt") rep = "<";
            else if (k == "gt") rep = ">";
            else if (k == "quot") rep = "\"";
            else if (k == "apos") rep = "'";
            else if (k == "nbsp") rep = QChar(0xA0);
        }
        out += rep;
    }
    out += t.mid(last);
    return out;
}

bool safeHref(const QString& h)
{
    QString t;
    for (QChar c : h)
        if (c.unicode() > 0x20 && c.unicode() != 0x7f)
            t += c;
    static const QRegularExpression scheme(QStringLiteral("^([a-z][a-z0-9+.-]*):"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression ok(QStringLiteral("^(https?|mailto|tel)$"),
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = scheme.match(t);
    return !m.hasMatch() || ok.match(m.captured(1)).hasMatch();
}

bool isSpace(QChar c)
{
    return c == u' ' || (c >= u'\t' && c <= u'\r');
}

bool isTagStart(QChar c)
{
    return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
}

// The first `</tag >` at or after `from`: where it ends, or the end of the text.
qsizetype afterEndTag(const QString& html, const QString& tag, qsizetype from)
{
    const QString open = QStringLiteral("</") + tag;
    while ((from = html.indexOf(open, from, Qt::CaseInsensitive)) >= 0) {
        from += open.size();
        while (from < html.size() && isSpace(html.at(from)))
            ++from;
        if (from < html.size() && html.at(from) == u'>')
            return from + 1;
    }
    return html.size();
}

struct Tag {
    QString name;
    bool closing = false;
    QList<QPair<QString, QString>> attrs;      // as written, in order
};

// Reads the tags of one text. The grammar is the patcher's, a regular expression
// there: `</name attr attr=v attr="v" attr='v' />`, and a `<` that starts no such
// thing is text. By hand, because the expression looks at the whole rest of the
// text again for each `<` of `<a <a <a …`, and gives up on a very long tag.
class TagReader {
public:
    explicit TagReader(const QString& html) : m_html(html) {}

    // The tag that starts at `at` (a `<`) and where it ends, or -1.
    qsizetype read(qsizetype at, Tag* tag)
    {
        if (m_text.contains(at))
            return -1;
        m_unquoted.clear();
        const qsizetype end = scan(at + 1, tag);
        if (end < 0)
            // What stopped this one also stops a tag that would start within it,
            // outside of quotes: it goes through the same characters.
            for (qsizetype i : std::as_const(m_unquoted))
                m_text.insert(i);
        return end;
    }

private:
    QChar at(qsizetype i) const { return i < m_html.size() ? m_html.at(i) : QChar(); }
    void skipSpace(qsizetype& i) const { while (isSpace(at(i))) ++i; }

    // A run without quotes, spaces and `>` — nor `/` and `=`, in a name.
    QString word(qsizetype& i, bool name)
    {
        const qsizetype from = i;
        for (; i < m_html.size(); ++i) {
            const QChar c = m_html.at(i);
            if (isSpace(c) || c == u'"' || c == u'\'' || c == u'>' || (name && (c == u'/' || c == u'=')))
                break;
            // Not `</`: its slash ends a name here, but starts an end tag there.
            if (c == u'<' && !(name && at(i + 1) == u'/'))
                m_unquoted.append(i);
        }
        return m_html.mid(from, i - from);
    }

    qsizetype scan(qsizetype i, Tag* tag)
    {
        tag->closing = at(i) == u'/';
        if (tag->closing)
            ++i;
        const qsizetype from = i;
        if (!isTagStart(at(i)))
            return -1;
        while (isTagStart(at(i)) || at(i) == u'-' || (at(i) >= u'0' && at(i) <= u'9'))
            ++i;
        tag->name = m_html.mid(from, i - from).toLower();
        for (;;) {
            const bool spaced = isSpace(at(i));
            skipSpace(i);
            if (at(i) == u'/' && at(i + 1) == u'>')
                return i + 2;
            if (at(i) == u'>')
                return i + 1;
            const QString name = spaced ? word(i, true) : QString();
            if (name.isEmpty())
                return -1;
            QString value;
            qsizetype v = i;
            skipSpace(v);
            if (at(v) == u'=') {
                skipSpace(++v);
                const QChar quote = at(v);
                if (quote == u'"' || quote == u'\'') {
                    const qsizetype close = m_html.indexOf(quote, v + 1);
                    if (close < 0)
                        return -1;
                    value = m_html.mid(v + 1, close - v - 1);
                    v = close + 1;
                } else if ((value = word(v, false)).isEmpty()) {
                    return -1;
                }
                i = v;
            }
            tag->attrs.append({name, value});
        }
    }

    const QString& m_html;
    QList<qsizetype> m_unquoted;       // each `<` the current scan went over, outside of quotes
    QSet<qsizetype> m_text;            // each `<` known to start no tag
};

} // namespace

QString sanitizeInline(const QString& html)
{
    QString out;
    QStringList stack;            // open tags, innermost last
    QHash<QString, int> open;     // … and how many of each
    const auto pop = [&] {
        --open[stack.last()];
        out += "</" + stack.takeLast() + ">";
    };
    TagReader reader(html);
    qsizetype pos = 0;
    while (pos < html.size()) {
        if (html.at(pos) != u'<') {
            qsizetype next = html.indexOf(u'<', pos);
            if (next < 0)
                next = html.size();
            out += escape(decode(html.mid(pos, next - pos)));
            pos = next;
            continue;
        }
        if (QStringView(html).mid(pos, 4) == QLatin1String("<!--")) {
            const qsizetype end = html.indexOf(QLatin1String("-->"), pos + 4);
            pos = end < 0 ? html.size() : end + 3;
            continue;
        }
        Tag t;
        const qsizetype end = reader.read(pos, &t);
        if (end < 0) {
            out += QStringLiteral("&lt;");
            ++pos;
            continue;
        }
        pos = end;
        if (dropTags().contains(t.name)) {
            if (!t.closing)
                pos = afterEndTag(html, t.name, pos);
            continue;
        }
        if (!inlineTags().contains(t.name))
            continue;
        if (t.closing) {
            if (open.value(t.name) > 0) {
                while (stack.last() != t.name)
                    pop();
                pop();
            }
            continue;
        }
        // setAttribute semantics: a repeated attribute's last value wins.
        QList<QPair<QString, QString>> attrs;
        for (const auto& a : std::as_const(t.attrs)) {
            const QString name = a.first.toLower();
            const bool link = name == "href" && t.name == "a";
            if (!link && name != "class" && name != "title" && name != "lang" && name != "dir")
                continue;
            const QString val = decode(a.second);
            if (link && !safeHref(val))
                continue;
            const auto same = std::find_if(attrs.begin(), attrs.end(),
                                           [&name](const auto& p) { return p.first == name; });
            if (same != attrs.end())
                same->second = val;
            else
                attrs.append({name, val});
        }
        out += "<" + t.name;
        for (const auto& p : attrs)
            out += " " + p.first + "=\"" + escape(p.second) + "\"";
        out += ">";
        if (t.name != "br" && t.name != "wbr") {
            stack.append(t.name);
            ++open[t.name];
        }
    }
    while (!stack.isEmpty())
        pop();
    return out;
}

QString cssName(const QString& key)
{
    if (key == "cssFloat")
        return QStringLiteral("float");
    if (key.startsWith(QLatin1String("--")))         // a custom property: case counts
        return key;
    if (key.contains(u'-'))
        return key.toLower();
    QString out;
    for (QChar c : key) {
        if (c.isUpper()) {
            out += u'-';
            out += c.toLower();
        } else {
            out += c;
        }
    }
    // Vendor prefixes: WebkitTransform -> -webkit-transform (already leading dash).
    return out;
}

} // namespace wuihtml
