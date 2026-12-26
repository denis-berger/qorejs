#pragma once

#include <QRegularExpression>
#include <QObject>
#include <QStringList>

class JsRegularExpression : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsRegularExpression() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsRegularExpression(const QString& pattern)
        : QObject(nullptr), m_re(pattern) {}
    Q_INVOKABLE JsRegularExpression(const QString& pattern, int opts)
        : QObject(nullptr),
          m_re(pattern, QRegularExpression::PatternOptions(opts)) {}

    Q_INVOKABLE QString pattern() const          { return m_re.pattern(); }
    Q_INVOKABLE void setPattern(const QString& p) { m_re.setPattern(p); }
    Q_INVOKABLE int patternOptions() const       { return int(m_re.patternOptions()); }
    Q_INVOKABLE void setPatternOptions(int opts) {
        m_re.setPatternOptions(QRegularExpression::PatternOptions(opts));
    }
    Q_INVOKABLE bool isValid() const             { return m_re.isValid(); }
    Q_INVOKABLE QString errorString() const      { return m_re.errorString(); }
    Q_INVOKABLE int patternErrorOffset() const   { return m_re.patternErrorOffset(); }

    Q_INVOKABLE bool match(const QString& subject) const {
        return m_re.match(subject).hasMatch();
    }
    Q_INVOKABLE bool match(const QString& subject, int offset) const {
        return m_re.match(subject, offset).hasMatch();
    }

    Q_INVOKABLE QStringList capture(const QString& subject) const {
        QStringList result;
        auto m = m_re.match(subject);
        if (m.hasMatch()) {
            for (int i = 0; i <= m.lastCapturedIndex(); i++)
                result.append(m.captured(i));
        }
        return result;
    }

    Q_INVOKABLE QStringList capture(const QString& subject, int offset) const {
        QStringList result;
        auto m = m_re.match(subject, offset);
        if (m.hasMatch()) {
            for (int i = 0; i <= m.lastCapturedIndex(); i++)
                result.append(m.captured(i));
        }
        return result;
    }

    Q_INVOKABLE QStringList allCaptures(const QString& subject) const {
        QStringList result;
        auto it = m_re.globalMatch(subject);
        while (it.hasNext()) {
            auto m = it.next();
            result.append(m.captured(0));
        }
        return result;
    }

    Q_INVOKABLE QStringList split(const QString& subject) const {
        // The text before every match (even if empty) and the rest after the last. Not
        // String.prototype.split: a pattern that matches nothing at all gives an empty
        // text at both ends, and captured groups are not in the result.
        QStringList result;
        if (subject.isEmpty()) { result.append(QString()); return result; }
        auto it = m_re.globalMatch(subject);
        int pos = 0;
        while (it.hasNext()) {
            auto m = it.next();
            result.append(subject.mid(pos, m.capturedStart() - pos));
            pos = m.capturedEnd();
        }
        result.append(subject.mid(pos));
        return result;
    }

    Q_INVOKABLE QString replace(const QString& subject, const QString& replacement) const {
        return QString(subject).replace(m_re, replacement);
    }

    enum PatternOption {
        NoPatternOption                = QRegularExpression::NoPatternOption,
        CaseInsensitiveOption          = QRegularExpression::CaseInsensitiveOption,
        MultilineOption                = QRegularExpression::MultilineOption,
        DotMatchesEverythingOption     = QRegularExpression::DotMatchesEverythingOption,
        InvertedGreedinessOption       = QRegularExpression::InvertedGreedinessOption,
        UseUnicodePropertiesOption     = QRegularExpression::UseUnicodePropertiesOption,
        DontCaptureOption              = QRegularExpression::DontCaptureOption,
        ExtendedPatternSyntaxOption    = QRegularExpression::ExtendedPatternSyntaxOption,
    };
    Q_ENUM(PatternOption)

private:
    QRegularExpression m_re;
};
