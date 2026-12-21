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
    if (connection.write(request + '\n') != request.size()+1)
        return transportError("Could not queue the request.");
    while (connection.bytesToWrite()) {
        if (!connection.waitForBytesWritten(responseTimeout))
            return transportError("Could not send the request to Rowseed.");
    }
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

                const auto bytes = connection->readLine(maxRequest + 2);
                WorkspaceApi::Reply reply;
                const auto request = QJsonDocument::fromJson(bytes);
                if (!bytes.endsWith('\n') || !request.isObject()) {
                    reply.body = transportError("Send one valid JSON object.");
                } else if (request.object().value("version").toInt() == 1 &&
                           request.object().value("method").toString() == "ping") {
                    // Preferences can check connectivity without accessing the workspace.
                    reply.body = {{"result", QJsonObject{{"app", "Rowseed"}}}};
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
                        "attach_files", "query_sql", "save_link", "apply_batch",
                        "create_from_template", "import_library_files"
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
    QFile output;
    if (!output.open(stdout, QIODevice::WriteOnly))
        return 1;
    // A pipe may deliver the compact JSON in many short reads. The client closes
    // stdin after one request. Bound the read even if the sender omits EOF.
    QByteArray input(maxRequest + 2, '\0');
    const auto count = std::fread(input.data(), 1, size_t(input.size()), stdin);
    const auto reply = std::ferror(stdin) || count == size_t(input.size())
            ? transportError("Could not read a complete request within one megabyte.")
            : exchange(input.left(int(count)).trimmed());
    output.write(replyBytes(reply));
    output.flush();
    return reply.contains("error") ? 1 : 0;
}
