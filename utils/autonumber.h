#pragma once
#include <QMap>
#include <QSqlQuery>
#include <QVariant>
#include <limits>

// One allocator per write transaction. The watermark lives in collection metadata
// and rolls back with the preview. A manual value invalidates the cached maximum.
class AutoNumbers {
    QMap<int, qint64> last;
public:
    void invalidate(int id) { last.remove(id); }

    QVariant next(QSqlDatabase db, const QString &table, const QString &metadata,
                  int column, int id, bool numeric, const QString &prefix)
    {
        QSqlQuery q(db);
        const auto key = QString("rowseed:counter:%1").arg(id);
        if (!last.contains(id)) {
            const QString col = QString("\"%1\"").arg(column);
            const QString expr = numeric ? col : QString("substr(%1,length(?)+1)").arg(col);
            QString sql = "SELECT MAX(CAST(" + expr + " AS INTEGER)) FROM " + table;
            if (!numeric) sql += " WHERE substr(" + col + ",1,length(?))=?";
            if (!q.prepare(sql)) return {};
            if (!numeric) for (int i=0;i<3;++i) q.addBindValue(prefix);
            if (!q.exec() || !q.next()) return {};
            const auto highest = q.value(0).toLongLong();
            q.finish();
            q.prepare("SELECT value FROM " + metadata + " WHERE key=?");
            q.addBindValue(key);
            if (!q.exec()) return {};
            const bool exists = q.next();
            last[id] = qMax(highest, exists ? q.value(0).toLongLong() : 0LL);
            q.finish();
            if (!exists) {
                q.prepare("INSERT INTO " + metadata + "(key,value) VALUES (?,0)");
                q.addBindValue(key);
                if (!q.exec()) return {};
            }
        }
        if (last[id] == std::numeric_limits<qint64>::max()) return {};
        const auto n = ++last[id];
        q.prepare("UPDATE " + metadata + " SET value=? WHERE key=?");
        q.addBindValue(n);
        q.addBindValue(key);
        if (!q.exec() || q.numRowsAffected()!=1) return {};
        return numeric ? QVariant(n) : QVariant(prefix + QString("%1").arg(n,4,10,QChar('0')));
    }
};
