#ifndef COLLECTIONPREFERENCES_H
#define COLLECTIONPREFERENCES_H

#include <QJsonObject>
#include <QStringList>

namespace CollectionPreferences
{
QStringList names(int collection, const QString &category);
QJsonObject load(int collection, const QString &category, const QString &name);
bool save(int collection, const QString &category, const QString &name, const QJsonObject &value);
bool remove(int collection, const QString &category, const QString &name);
}

#endif
