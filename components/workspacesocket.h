#ifndef WORKSPACESOCKET_H
#define WORKSPACESOCKET_H

#include <QLocalServer>
#include <QDeadlineTimer>
#include "workspaceapi.h"

class WorkspaceSocket : public QLocalServer
{
    Q_OBJECT

public:
    explicit WorkspaceSocket(QObject *parent = nullptr);
    static int sendRequest();

signals:
    void preparingWrite();
    void workspaceChanged(int collection, bool collectionListChanged);

private:
    struct Preview {
        QString token;
        QJsonObject request;
        QDeadlineTimer expires;
    };
    QList<Preview> previews;
    WorkspaceApi::Reply dispatch(QJsonObject request);
};

#endif
