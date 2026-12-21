#pragma once

#include <QJsonObject>
#include <QStringList>

namespace RecordReferences {
QStringList databases();
bool linkDatabase(const QString &path);
void unlinkDatabase(const QString &path);
QStringList copy(int collection, const QList<int> &records);
QJsonObject resolve(const QStringList &references);
}
