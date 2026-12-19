#pragma once

#include <QDate>
#include <QImage>
#include <QMap>
#include <QStringList>
#include <QVariant>

namespace Organizer {
struct Record {
    int collection = 0, id = 0, tagColumn = 0, groupColumn = 0, modified = 0;
    QString name, title, tags, search, group, groupName, dateName;
    QVariant oldTags, oldGroup;
    QDate date;
    QMap<QString, QString> choices;
    QMap<QString, QString> files; // stored path to display name
};

QList<Record> read(QString &error);
QString editTags(const QList<Record> &records, QString remove, QString add);
QString move(const Record &record, const QString &choice);

struct Analysis {
    QByteArray digest;
    qint64 bytes = 0;
    QSize size;
    QImage preview;
    QString description;
    bool similar(const Analysis &other) const;
};
Analysis inspect(const QString &path);
#ifdef Q_OS_MACOS
QStringList classify(const QImage &image, QString &error);
#endif
}
