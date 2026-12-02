#ifndef CASCADECHOICES_H
#define CASCADECHOICES_H

#include <QJsonArray>
#include <QMap>
#include <QString>

namespace CascadeChoices {
bool enabled(const QString &properties);
QJsonArray tree(const QString &properties);
QString encode(const QJsonArray &choices);
QMap<QString, QString> paths(const QJsonArray &choices);
}

#endif
