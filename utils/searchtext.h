#pragma once
#include <QRegularExpression>
#include <QMap>

namespace SearchText {
// Match both composed and decomposed Latin text. Keep Spanish ñ distinct.
inline QString pattern(const QString &input, bool accents, bool wildcards=false)
{
    static const auto variants = [] {
        QMap<QChar,QString> groups;
        for (int i=0xc0; i<=0x1eff; ++i) {
            const QChar c(i);
            if (!c.isLower()) continue;
            const QString parts=QString(c).normalized(QString::NormalizationForm_D);
            if (parts.size()>1 && parts.front().isLetter() && c!=QChar(0xf1)
                && parts.at(1).category()==QChar::Mark_NonSpacing)
                groups[parts.at(0)] += c;
        }
        return groups;
    }();
    QString regex="(?is)";
    for (const QChar c : input.normalized(QString::NormalizationForm_C).toCaseFolded()) {
        if (wildcards && c=='%') { regex += ".*"; continue; }
        if (wildcards && c=='_') { regex += "."; continue; }
        const auto parts=QString(c).normalized(QString::NormalizationForm_D);
        if (accents && c!=QChar(0xf1) && variants.contains(parts.front())) {
            const QChar base=parts.front();
            regex += "["+QString(base)+variants.value(base)+"]";
            if (base=='n') regex += "(?!\\x{303})";
            regex += "\\p{Mn}*+";
        } else if (parts.size()>1 && c.isLetter()) {
            regex += "(?:"+QString(c)+"|"+parts+")";
        } else regex += c.isLetterOrNumber() || c.isSurrogate() ? QString(c) : QRegularExpression::escape(QString(c));
    }
    return regex;
}

inline QString predicate(const QString &column, const QString &term, bool accents, bool literal, bool exact=false)
{
    auto regex = pattern(term,accents,!literal && !exact);
    if (exact) regex="\\A(?:"+regex+")\\z";
    return column+" REGEXP '"+regex.replace("'","''")+"'";
}
}
