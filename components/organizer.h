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
    QVariant oldTags, oldGroup, originalTags;
    QDate date;
    QMap<QString, QString> choices;
    QMap<QString, QString> files; // stored path to display name
};

QList<Record> read(QString &error);
bool searchIndexReady();
QList<int> matching(const QList<Record> &rows, const QString &term, bool accents=false);
QString editTags(const QList<Record> &records, QString remove, QString add, QList<Record> *undo = nullptr);
QString undoTags(const QList<Record> &rows);
QString move(const Record &record, const QString &choice);

struct Analysis {
    QByteArray digest;
    qint64 bytes = 0;
    QSize size;
    QImage preview;
    QImage colorSample;
    QString description;
    bool similar(const Analysis &other) const;
};
Analysis inspect(const QString &path);
#ifdef Q_OS_MACOS
QStringList classify(const QImage &image, QString &error);
#endif
}
