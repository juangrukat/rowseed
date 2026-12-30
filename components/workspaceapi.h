#ifndef WORKSPACEAPI_H
#define WORKSPACEAPI_H

#include <QJsonObject>
#include <QVariant>
#include <QMap>

class WorkspaceApi
{
public:
    struct Reply {
        QJsonObject body;
        int changedCollection = 0;
        bool collectionListChanged = false;
    };

    static QMap<int, QVariant> derivedValues(int collectionId, int recordId);
    static Reply execute(const QJsonObject &request);

private:
    friend class WorkspaceSocket;
    static Reply executeRequest(const QJsonObject &request, bool singleUsePreview);
};

#endif
