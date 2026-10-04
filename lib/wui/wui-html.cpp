#include "wui-html.h"

#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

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

} // namespace

QString sanitizeInline(const QString& html)
{
    static const QRegularExpression tok(QStringLiteral(
        R"re(<!--[\s\S]*?(?:-->|\z)|<(\/?)([a-zA-Z][a-zA-Z0-9-]*)((?:\s+[^\s"'>\/=]+(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^\s"'>]+))?)*)\s*\/?>|[^<]+|<)re"));
    static const QRegularExpression attr(QStringLiteral(
        R"re(([^\s"'>\/=]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+)))?)re"));
    QString out;
    QStringList stack;            // open tags, innermost last
    qsizetype pos = 0;
    while (pos < html.size()) {
        const auto m = tok.match(html, pos);
        if (!m.hasMatch() || m.capturedStart() != pos)
            break;                // cannot happen: `<` and [^<]+ cover every position
        pos = m.capturedEnd();
        const QString all = m.captured(0);
        if (all.startsWith(QLatin1String("<!--")))
            continue;
        if (m.captured(2).isEmpty()) {
            out += escape(decode(all));
            continue;
        }
        const QString tag = m.captured(2).toLower();
        const bool closing = m.captured(1) == "/";
        if (dropTags().contains(tag)) {
            if (closing)
                continue;
            const QRegularExpression end(QStringLiteral("</%1\\s*>").arg(tag),
                                         QRegularExpression::CaseInsensitiveOption);
            const auto e = end.match(html, pos);
            pos = e.hasMatch() ? e.capturedEnd() : html.size();
            continue;
        }
        if (!inlineTags().contains(tag))
            continue;
        if (closing) {
            const qsizetype i = stack.lastIndexOf(tag);
            if (i < 0)
                continue;
            while (stack.size() > i)
                out += "</" + stack.takeLast() + ">";
            continue;
        }
        // setAttribute semantics: a repeated attribute's last value wins.
        QList<QPair<QString, QString>> attrs;
        auto ai = attr.globalMatch(m.captured(3));
        while (ai.hasNext()) {
            const auto a = ai.next();
            const QString name = a.captured(1).toLower();
            const QString val = decode(a.hasCaptured(2) ? a.captured(2)
                                     : a.hasCaptured(3) ? a.captured(3)
                                                        : a.captured(4));
            const bool allowed = name == "class" || name == "title" || name == "lang"
                                 || name == "dir" || (name == "href" && tag == "a" && safeHref(val));
            if (!allowed)
                continue;
            bool replaced = false;
            for (auto& p : attrs)
                if (p.first == name) { p.second = val; replaced = true; }
            if (!replaced)
                attrs.append({name, val});
        }
        out += "<" + tag;
        for (const auto& p : attrs)
            out += " " + p.first + "=\"" + escape(p.second) + "\"";
        out += ">";
        if (tag != "br" && tag != "wbr")
            stack.append(tag);
    }
    while (!stack.isEmpty())
        out += "</" + stack.takeLast() + ">";
    return out;
}

QString cssName(const QString& key)
{
    if (key == "cssFloat")
        return QStringLiteral("float");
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
