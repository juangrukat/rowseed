#include "mcpsetuppage.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QString findUv()
{
    // Finder and desktop launchers often omit the user's shell paths.
    QStringList paths{QDir::homePath() + "/.local/bin", QDir::homePath() + "/.cargo/bin"};
#ifdef Q_OS_WIN
    paths << qEnvironmentVariable("LOCALAPPDATA") + "/Microsoft/WinGet/Links";
#else
    paths << "/opt/homebrew/bin" << "/usr/local/bin";
#endif
    const auto uv = QStandardPaths::findExecutable("uv");
    return uv.isEmpty() ? QStandardPaths::findExecutable("uv", paths) : uv;
}

QString findCodex()
{
    auto cli = QStandardPaths::findExecutable("codex");
#ifdef Q_OS_MACOS
    if (cli.isEmpty())
        cli = QStandardPaths::findExecutable("codex", {
            "/Applications/Codex.app/Contents/Resources",
            "/Applications/ChatGPT.app/Contents/Resources/codex-cli/CodexCLI.app/Contents/MacOS",
            "/opt/homebrew/bin", "/usr/local/bin"});
#endif
    return cli;
}

QString prepareServer()
{
    const QStringList names{"rowseed_mcp.py", "rowseed_import.py"};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QList<QByteArray> files;
    for (const auto &name : names) {
        QFile source(":/mcp/" + name);
        if (!source.open(QIODevice::ReadOnly))
            return {};
        files << source.readAll();
        hash.addData(files.last());
    }
    const auto base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto path = base + "/mcp/" + QString::fromLatin1(hash.result().toHex().left(16));
    if (base.isEmpty() || !QDir().mkpath(path))
        return {};
    for (int i = 0; i < names.size(); ++i) {
        QSaveFile output(path + "/" + names[i]);
        if (!output.open(QIODevice::WriteOnly) || output.write(files[i]) != files[i].size() || !output.commit())
            return {};
    }
    return path + "/" + names.first();
}

QString configuration(int format, const QString &uv, const QStringList &args)
{
    const auto array = QJsonArray::fromStringList(args);
    if (format == 0) {
        QStringList words{"codex", "mcp", "add", "rowseed", "--"};
        for (auto word : QStringList{uv} + args) {
#ifdef Q_OS_WIN
            word.replace("'", "''");
#else
            word.replace("'", "'\\''");
#endif
            words << "'" + word + "'";
        }
        return words.join(' ');
    }
    if (format == 1) {
        const auto command = QJsonDocument(QJsonArray{uv}).toJson(QJsonDocument::Compact);
        return QStringLiteral("[mcp_servers.rowseed]\ncommand = %1\nargs = %2")
            .arg(QString::fromUtf8(command.mid(1, command.size() - 2)),
                 QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
    }
    const QJsonObject server{{"command", uv}, {"args", array}};
    return QString::fromUtf8(QJsonDocument(QJsonObject{
        {"mcpServers", QJsonObject{{"rowseed", server}}}}).toJson(QJsonDocument::Indented));
}
}

McpSetupPage::McpSetupPage(const QString &executable, QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(9);
    setMinimumWidth(510);
    auto label = [this, layout](const QString &text) {
        auto *item = new QLabel(text, this);
        item->setWordWrap(true);
        layout->addWidget(item);
        return item;
    };
    auto *heading = label(tr("Connect an AI assistant"));
    auto font = heading->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() + 3);
    heading->setFont(font);
    label(tr("MCP lets a trusted assistant search, import, edit and delete records. "
             "It can also read local files and run SQL. Your provider may receive data."));
    layout->addSpacing(4);
    label(tr("<b>1. Prepare the local server</b><br>The server is included. The first check may download Python and packages via uv."));
    auto *row = new QHBoxLayout;
    layout->addLayout(row);
    auto *check = new QPushButton(tr("Set up and test"), this);
    check->setObjectName("prepareMcp");
    check->setAutoDefault(false);
    check->setStyleSheet("QPushButton:enabled { background: palette(highlight); color: palette(highlighted-text); }");
    row->addWidget(check);
    auto *install = new QLabel(tr("<a href=\"https://docs.astral.sh/uv/getting-started/installation/\">Install uv</a>"), this);
    install->setOpenExternalLinks(true);
    row->addWidget(install);
    row->addStretch();
    auto *status = label(QString());
    status->setObjectName("mcpStatus");
    status->setTextFormat(Qt::PlainText);
    layout->addSpacing(5);
    auto *clientRow = new QHBoxLayout;
    layout->addLayout(clientRow);
    clientRow->addWidget(new QLabel(tr("<b>2. Connect your client</b>"), this));
    auto *client = new QComboBox(this);
    client->setObjectName("mcpClient");
    client->addItems({tr("Codex CLI"), tr("Codex · TOML"), tr("MCP client · JSON")});
    clientRow->addWidget(client, 1);
    auto *copy = new QPushButton(tr("Copy"), this);
    copy->setObjectName("copyMcp");
    clientRow->addWidget(copy);
    copy->setAutoDefault(false);
    const auto codex = findCodex();
    auto *add = new QPushButton(tr("Add to Codex"), this);
    add->setObjectName("addToCodex");
    add->setAutoDefault(false);
    add->setEnabled(false);
    clientRow->insertWidget(2, add);
    auto *help = label(QString());
    client->setAccessibleName(tr("Client and configuration format"));
    auto *preview = new QPlainTextEdit(this);
    preview->setObjectName("mcpConfig");
    preview->setReadOnly(true);
    preview->setAccessibleName(tr("MCP client configuration"));
    preview->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto colors = preview->palette();
    colors.setColor(QPalette::PlaceholderText, colors.color(QPalette::Mid));
    preview->setPalette(colors);
    preview->setPlaceholderText(tr("Your configuration will appear here after a successful check."));
    preview->setMinimumHeight(68);
    layout->addWidget(preview, 1);
    label(tr("<b>3. Close Preferences</b> and keep Rowseed open. Restart your client and ask "
             "“List my Rowseed collections.” Remove the server in your client to disconnect."));
    auto *process = new QProcess(this);
    process->setStandardInputFile(QProcess::nullDevice());
    auto *timeout = new QTimer(this);
    timeout->setSingleShot(true);
    auto *registration = new QProcess(this);
    registration->setStandardInputFile(QProcess::nullDevice());
    auto refresh = [=] {
        const int index = client->currentIndex();
#ifdef Q_OS_WIN
        const auto terminal = tr("Run this command in PowerShell with the Codex CLI installed.");
#else
        const auto terminal = tr("Run this command in Terminal with the Codex CLI installed.");
#endif
        const bool automatic = !codex.isEmpty() && index == 0;
        add->setVisible(automatic);
        help->setText(automatic ? tr("Add to Codex updates your user settings. You can also copy the command and run it yourself.")
                      : index == 0 ? terminal : index == 1
                      ? tr("Add this section to ~/.codex/config.toml. Replace any existing Rowseed section.")
                      : tr("Merge the rowseed entry into your client’s mcpServers settings. Keep other servers."));
        const auto args = process->arguments();
        const bool ready = process->property("ready").toBool();
        preview->setPlainText(ready ? configuration(index, process->program(), args.mid(0, args.size() - 1)) : QString());
        add->setEnabled(ready && registration->state() == QProcess::NotRunning);
        copy->setEnabled(ready);
        copy->setText(tr("Copy"));
    };
    connect(client, qOverload<int>(&QComboBox::currentIndexChanged), this, refresh);
    connect(copy, &QPushButton::clicked, this, [=] {
        QApplication::clipboard()->setText(preview->toPlainText());
        copy->setText(tr("Copied"));
    });
    // Inspect the client only on explicit request. Never display other servers or their environment.
    auto *deadline = new QTimer(this);
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, registration, &QProcess::kill);
    auto finish = [=](const QString &message) {
        deadline->stop();
        status->setText(message);
        check->setEnabled(true);
        client->setEnabled(true);
        refresh();
    };
    connect(add, &QPushButton::clicked, this, [=] {
        add->setEnabled(false);
        check->setEnabled(false);
        client->setEnabled(false);
        status->setText(tr("Checking Codex settings…"));
        deadline->start(15000);
        registration->start(codex, {"mcp", "list", "--json"});
    });
    connect(registration, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(tr("Could not open Codex. Use the manual settings below."));
    });
    connect(registration, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [=](int code, QProcess::ExitStatus exit) {
        const auto result = registration->readAllStandardOutput();
        registration->readAllStandardError();
        if (code != 0 || exit != QProcess::NormalExit) {
            finish(tr("Could not confirm registration. Check Codex settings before retrying."));
            return;
        }
        if (registration->arguments().at(1) == "add") {
            finish(tr("Added to Codex. Close Preferences and restart Codex."));
            return;
        }
        const auto servers = QJsonDocument::fromJson(result);
        if (!servers.isArray()) {
            finish(tr("Could not read Codex settings. Use the manual settings below."));
            return;
        }
        for (const auto &item : servers.array()) {
            if (item.toObject().value("name").toString() == "rowseed") {
                finish(tr("Rowseed already exists in Codex. Check its settings to update it."));
                return;
            }
        }
        status->setText(tr("Adding Rowseed to Codex…"));
        const auto args = process->arguments();
        deadline->start(15000);
        registration->start(codex, QStringList{"mcp", "add", "rowseed", "--", process->program()}
                                    + args.mid(0, args.size() - 1));
    });
    auto detect = [=] {
        const auto uv = findUv();
        install->setVisible(uv.isEmpty());
        status->setText(uv.isEmpty() ? tr("Install uv, then click Set up and test again.")
                                      : tr("uv found. Ready to check the server."));
        return uv;
    };
    detect();
    refresh();
    connect(check, &QPushButton::clicked, this, [=] {
        status->setToolTip(QString());
        process->setProperty("ready", false);
        refresh();
        const auto uv = detect();
        if (uv.isEmpty())
            return;
        const auto script = prepareServer();
        if (script.isEmpty()) {
            status->setText(tr("Could not save the server. Check your app data folder permissions."));
            return;
        }
        status->setText(tr("Preparing dependencies and checking the connection…"));
        check->setEnabled(false);
        timeout->start(120000);
        process->start(uv, {"run", "--script", script, "--app", executable, "--check"});
    });
    connect(timeout, &QTimer::timeout, process, &QProcess::kill);
    connect(process, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            timeout->stop();
            check->setEnabled(true);
            status->setText(tr("Could not start uv. Check the installation and retry."));
        }
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [=](int code, QProcess::ExitStatus exit) {
        const bool expired = !timeout->isActive();
        timeout->stop();
        check->setEnabled(true);
        const int count = process->readAllStandardOutput().trimmed().toInt();
        const bool ready = exit == QProcess::NormalExit && code == 0 && count > 0;
        process->setProperty("ready", ready);
        const auto details = QString::fromUtf8(process->readAllStandardError()).trimmed();
        status->setToolTip(details.toHtmlEscaped());
        status->setText(ready ? tr("Local server ready with %1 tools. Connect your client below.").arg(count)
                        : expired ? tr("Check timed out. Check your network and retry.")
                        : tr("Check failed. %1").arg(details.section('\n', -1).left(150)));
        refresh();
    });
}
