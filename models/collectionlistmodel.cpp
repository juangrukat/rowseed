/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "collectionlistmodel.h"
#include "../components/collectionpreferences.h"
#include "../widgets/workspaceicons.h"
#include "../components/databasemanager.h"

#include <QtSql/QSqlRecord>
#include <QtGui/QIcon>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

CollectionListModel::CollectionListModel(QObject *parent) :
    QSqlTableModel(parent, DatabaseManager::getInstance().getDatabase())
{
    //save data to db immediately after change
    setEditStrategy(QSqlTableModel::OnFieldChange);

    setTable("collections");
    setSort(4, Qt::AscendingOrder); //order by c_order
    select();
}

QVariant CollectionListModel::data(const QModelIndex &idx, int role) const
{
    if (role == Qt::DecorationRole) {
        const int collection = QSqlTableModel::data(index(idx.row(), 0), Qt::EditRole).toInt();
        const auto custom = WorkspaceIcons::icon(CollectionPreferences::load(collection, "form", "icon"));
        if (!custom.isNull())
            return QVariant::fromValue(custom);
        QIcon i(":/images/icons/collectionlistitem.png");
        return i.pixmap(16, 16);
    } else {
        return QSqlTableModel::data(idx, role);
    }
}

bool CollectionListModel::setData(const QModelIndex &index,
                                  const QVariant &value, int role)
{
    if (value.toString().trimmed().isEmpty())
        return false;

    return QSqlTableModel::setData(index, value, role);
}

void CollectionListModel::addCollection(const int collectionOrder, const QString &name)
{
    QSqlRecord r = record();
    r.setValue(1, name);
    r.setValue(4, collectionOrder);
    insertRecord(-1, r);

    //changes are not applied even with on field change strategy
    //so call manually submit
    submitAll();
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------
