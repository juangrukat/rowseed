#ifndef FORMULAEVALUATOR_H
#define FORMULAEVALUATOR_H

#include <QHash>
#include <QString>
#include <QVariant>

class FormulaEvaluator
{
public:
    /**
     * Evaluate a formula referencing fields by [Field Name] (case-insensitive).
     * Supports +, -, *, /, parentheses, string literals "...", $now, $today.
     */
    static QString evaluate(const QString &formula, const QHash<QString, QVariant> &fieldValues);
};

#endif // FORMULAEVALUATOR_H
