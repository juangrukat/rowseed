#include "formulaevaluator.h"

#include <QDate>
#include <QDateTime>
#include <cmath>

namespace {

struct Value {
    bool isNumber = false;
    double num = 0.0;
    QString str;

    static Value fromNumber(double n)
    {
        Value v;
        v.isNumber = true;
        v.num = n;
        if (std::isfinite(n)) {
            if (std::fabs(n - std::round(n)) < 1e-9)
                v.str = QString::number(static_cast<qint64>(std::llround(n)));
            else
                v.str = QString::number(n, 'f', 2);
        } else {
            v.str = QString();
        }
        return v;
    }

    static Value fromString(const QString &s)
    {
        Value v;
        v.isNumber = false;
        v.str = s;
        bool ok = false;
        const double d = s.trimmed().toDouble(&ok);
        if (ok && std::isfinite(d)) {
            v.isNumber = true;
            v.num = d;
        }
        return v;
    }

    static Value fromVariant(const QVariant &var)
    {
        if (var.isNull() || !var.isValid())
            return fromNumber(0.0);
        if (var.type() == QVariant::Bool)
            return fromNumber(var.toBool() ? 1.0 : 0.0);
        if (var.type() == QVariant::Int || var.type() == QVariant::Double || var.type() == QVariant::LongLong)
            return fromNumber(var.toDouble());
        return fromString(var.toString());
    }
};

class Parser
{
public:
    Parser(const QString &src, const QHash<QString, QVariant> &values)
        : m_src(src), m_values(values) {}

    Value parseExpression()
    {
        Value left = parseTerm();
        while (true) {
            skipSpaces();
            if (match('+')) {
                Value right = parseTerm();
                if (left.isNumber && right.isNumber)
                    left = Value::fromNumber(left.num + right.num);
                else
                    left = Value::fromString(left.str + right.str);
            } else if (match('-')) {
                Value right = parseTerm();
                left = Value::fromNumber(left.num - right.num);
            } else {
                break;
            }
        }
        return left;
    }

private:
    Value parseTerm()
    {
        Value left = parseUnary();
        while (true) {
            skipSpaces();
            if (match('*')) {
                Value right = parseUnary();
                left = Value::fromNumber(left.num * right.num);
            } else if (match('/')) {
                Value right = parseUnary();
                left = (std::fabs(right.num) < 1e-12)
                        ? Value::fromString(QString())
                        : Value::fromNumber(left.num / right.num);
            } else {
                break;
            }
        }
        return left;
    }

    Value parseUnary()
    {
        skipSpaces();
        if (match('-')) {
            Value v = parseUnary();
            return Value::fromNumber(-v.num);
        }
        if (match('+'))
            return parseUnary();
        return parsePrimary();
    }

    Value parsePrimary()
    {
        skipSpaces();
        if (m_pos >= m_src.size())
            return Value::fromNumber(0.0);

        const QChar ch = m_src.at(m_pos);
        if (ch == '(') {
            ++m_pos;
            Value v = parseExpression();
            skipSpaces();
            match(')');
            return v;
        }
        if (ch == '[') {
            ++m_pos;
            const int start = m_pos;
            while (m_pos < m_src.size() && m_src.at(m_pos) != ']')
                ++m_pos;
            const QString fieldName = m_src.mid(start, m_pos - start).trimmed().toLower();
            match(']');
            return Value::fromVariant(m_values.value(fieldName));
        }
        if (ch == '"' || ch == '\'') {
            const QChar quote = ch;
            ++m_pos;
            const int start = m_pos;
            while (m_pos < m_src.size() && m_src.at(m_pos) != quote)
                ++m_pos;
            const QString lit = m_src.mid(start, m_pos - start);
            match(quote);
            Value v;
            v.isNumber = false;
            v.str = lit;
            return v;
        }
        if (ch == '$') {
            ++m_pos;
            const int start = m_pos;
            while (m_pos < m_src.size() && m_src.at(m_pos).isLetter())
                ++m_pos;
            const QString kw = m_src.mid(start, m_pos - start).toLower();
            if (kw == "today") {
                Value v;
                v.str = QDate::currentDate().toString(Qt::ISODate);
                return v;
            }
            if (kw == "now") {
                Value v;
                v.str = QDateTime::currentDateTime().toString(Qt::ISODate);
                return v;
            }
            return Value::fromString(QString());
        }
        if (ch.isDigit() || ch == '.') {
            const int start = m_pos;
            while (m_pos < m_src.size() && (m_src.at(m_pos).isDigit() || m_src.at(m_pos) == '.'))
                ++m_pos;
            return Value::fromNumber(m_src.mid(start, m_pos - start).toDouble());
        }
        ++m_pos;
        return Value::fromNumber(0.0);
    }

    void skipSpaces()
    {
        while (m_pos < m_src.size() && m_src.at(m_pos).isSpace())
            ++m_pos;
    }

    bool match(QChar c)
    {
        if (m_pos < m_src.size() && m_src.at(m_pos) == c) {
            ++m_pos;
            return true;
        }
        return false;
    }

    QString m_src;
    QHash<QString, QVariant> m_values;
    int m_pos = 0;
};

} // namespace

QString FormulaEvaluator::evaluate(const QString &formula, const QHash<QString, QVariant> &fieldValues)
{
    if (formula.trimmed().isEmpty())
        return {};
    Parser parser(formula, fieldValues);
    return parser.parseExpression().str;
}
