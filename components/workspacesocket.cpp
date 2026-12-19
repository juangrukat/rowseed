#include "workspacesocket.h"
#include "workspaceapi.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTimer>

#include <cstdio>

namespace {

constexpr qint64 maxRequest = 1024 * 1024;
constexpr int responseTimeout = 15000;

QString socketName()
{
    const auto home = QCryptographicHash::hash(QDir::homePath().toUtf8(), QCryptographicHash::Sha256);
    return "rowseed-" + QString::fromLatin1(home.toHex().left(16));
}

QByteArray replyBytes(const QJsonObject &reply)
{
    return QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n';
}

QJsonObject transportError(const QString &message)
{
    return {{"error", QJsonObject{{"code", "transport_error"}, {"message", message}}}};
}

QJsonObject exchange(const QByteArray &request)
{
    if (request.isEmpty() || request.size() > maxRequest || request.contains('\n'))
        return transportError("Send one JSON object no larger than one megabyte.");

    QLocalSocket connection;
    connection.connectToServer(socketName());
    if (!connection.waitForConnected(2000))
        return transportError("Open Rowseed before connecting to its workspace.");
    connection.write(request + '\n');
    if (connection.bytesToWrite() && !connection.waitForBytesWritten(responseTimeout))
        return transportError("Could not send the request to Rowseed.");
    while (!connection.canReadLine()) {
        if (!connection.waitForReadyRead(responseTimeout))
            return transportError("Rowseed did not send a complete response.");
    }
    const auto reply = QJsonDocument::fromJson(connection.readLine());
    return reply.isObject() ? reply.object() : transportError("Rowseed returned an invalid response.");
}

} // namespace

WorkspaceSocket::WorkspaceSocket(QObject *parent)
    : QLocalServer(parent)
{
    setSocketOptions(QLocalServer::UserAccessOption);
    if (!listen(socketName())) {
        QLocalSocket probe;
        probe.connectToServer(socketName());
        if (!probe.waitForConnected(200) && probe.error() == QLocalSocket::ConnectionRefusedError) {
            QLocalServer::removeServer(socketName());
            listen(socketName());
        }
    }
    if (!isListening())
        qWarning("Could not start Rowseed workspace automation.");

    connect(this, &QLocalServer::newConnection, this, [this] {
        while (hasPendingConnections()) {
            auto *connection = nextPendingConnection();
            connection->setReadBufferSize(maxRequest + 1);
            connect(connection, &QLocalSocket::disconnected, connection, &QObject::deleteLater);
            QTimer::singleShot(responseTimeout, connection, &QLocalSocket::abort);
            connect(connection, &QLocalSocket::readyRead, this, [this, connection] {
                if (!connection->canReadLine() && connection->bytesAvailable() <= maxRequest)
                    return;

                const auto bytes = connection->readLine(maxRequest + 1);
                WorkspaceApi::Reply reply;
                const auto request = QJsonDocument::fromJson(bytes);
                if (!bytes.endsWith('\n') || !request.isObject()) {
                    reply.body = transportError("Send one valid JSON object.");
                } else if (QApplication::activeModalWidget()) {
                    reply.body = {{"error", QJsonObject{{"code", "workspace_busy"},
                                                        {"message", "Close the open Rowseed dialog and try again."}}}};
                } else {
                    const auto object = request.object();
                    const auto method = object.value("method").toString();
                    static const QStringList writeMethods = {
                        "create_collection", "rename_collection", "delete_collection",
                        "add_field", "modify_field", "delete_field",
                        "apply_form", "insert_record", "update_record", "delete_record",
                        "attach_files", "query_sql", "save_link"
                    };
                    if (writeMethods.contains(method))
                        emit preparingWrite();
                    reply = WorkspaceApi::execute(object);
                }
                if (reply.changedCollection || reply.collectionListChanged)
                    emit workspaceChanged(reply.changedCollection, reply.collectionListChanged);
                connection->write(replyBytes(reply.body));
                connection->disconnectFromServer();
            });
        }
    });
}

int WorkspaceSocket::sendRequest()
{
    QFile input;
    QFile output;
    if (!input.open(stdin, QIODevice::ReadOnly) || !output.open(stdout, QIODevice::WriteOnly))
        return 1;
    const auto reply = exchange(input.read(maxRequest + 2).trimmed());
    output.write(replyBytes(reply));
    output.flush();
    return reply.contains("error") ? 1 : 0;
}
