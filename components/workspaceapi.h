#ifndef WORKSPACEAPI_H
#define WORKSPACEAPI_H

#include <QJsonObject>

class WorkspaceApi
{
public:
    struct Reply {
        QJsonObject body;
        int changedCollection = 0;
        bool collectionListChanged = false;
    };

    static Reply execute(const QJsonObject &request);
};

#endif
