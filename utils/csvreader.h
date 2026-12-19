#pragma once
#include <QStringList>
#include <QTextStream>

namespace CsvReader {
// An empty list denotes invalid quoting or EOF. An empty field is still a column.
inline QStringList row(QTextStream &stream, QChar separator)
{
    QStringList fields;
    QString field;
    bool quoted = false, closed = false;
    while (!stream.atEnd()) {
        const auto line = stream.readLine();
        for (int i = 0; i < line.size(); ++i) {
            const auto c = line.at(i);
            if (quoted) {
                if (c != '"') {
                    field += c;
                } else if (i + 1 < line.size() && line.at(i+1) == '"') {
                    field += '"';
                    ++i;
                } else {
                    quoted = false;
                    closed = true;
                }
            } else if (c == separator) {
                fields << field;
                field.clear();
                closed = false;
            } else if (closed) {
                return {};
            } else if (c == '"') {
                if (!field.isEmpty())
                    return {};
                quoted = true;
            } else {
                field += c;
            }
        }
        if (!quoted) {
            fields << field;
            return fields;
        }
        field += '\n';
    }
    return {};
}
}
