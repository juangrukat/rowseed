#ifndef WORKSPACESOCKET_H
#define WORKSPACESOCKET_H

#include <QLocalServer>

class WorkspaceSocket : public QLocalServer
{
    Q_OBJECT

public:
    explicit WorkspaceSocket(QObject *parent = nullptr);
    static int sendRequest();

signals:
    void preparingWrite();
    void workspaceChanged(int collection, bool collectionListChanged);
};

#endif
