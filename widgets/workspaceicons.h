#ifndef WORKSPACEICONS_H
#define WORKSPACEICONS_H

#include <QIcon>
#include <QJsonObject>

class QWidget;

namespace WorkspaceIcons {
QIcon icon(const QJsonObject &definition);
QIcon material(const QString &name);
QJsonObject choose(QWidget *parent, const QJsonObject &current, bool &accepted);
}

#endif
