#ifndef COLLECTIONPREFERENCES_H
#define COLLECTIONPREFERENCES_H

#include <QJsonObject>
#include <QStringList>

namespace CollectionPreferences
{
QStringList names(int collection, const QString &category);
QJsonObject load(int collection, const QString &category, const QString &name);
bool save(int collection, const QString &category, const QString &name, const QJsonObject &value);
bool saveInTransaction(int collection, const QString &category, const QString &name, const QJsonObject &value);
bool rename(int collection, const QString &category, const QString &from, const QString &to);
// Run inside the field deletion transaction, before the remaining columns shift.
bool adjustViewsForDeletion(int collection, int column);
QString adjustQueryForDeletion(const QString &query, int column);
bool remove(int collection, const QString &category, const QString &name);
}

#endif
