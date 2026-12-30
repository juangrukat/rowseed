/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "widgets/mainwindow.h"
#include "components/workspacesocket.h"
#include "utils/definitionholder.h"
#include "utils/materialtheme.h"
#include "utils/qtsingleapplication/qtsingleapplication.h"

#include <QtCore/QTranslator>
#include <QtCore/QLocale>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
#include <cstdio>
#include <functional>
#include <memory>
#include <cstring>


//-----------------------------------------------------------------------------
// Main
//-----------------------------------------------------------------------------

int main(int argc, char *argv[])
{
    if (argc == 2 && std::strcmp(argv[1], "--workspace-request") == 0) {
        QCoreApplication client(argc, argv);
        return WorkspaceSocket::sendRequest();
    }

    if (argc == 2 && std::strcmp(argv[1], "--sqlite-version") == 0) {
        QCoreApplication diagnostic(argc, argv);
        auto db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(":memory:");
        if (!db.open())
            return 1;
        QSqlQuery version(db);
        if (!version.exec("SELECT sqlite_version()") || !version.next())
            return 1;
        std::printf("%s\n", qPrintable(version.value(0).toString()));
        return 0;
    }

    //enable high DPI scaling on Windows and Linux
    //NOTE: don't move, must be called before QApplication initialization
    //or it won't work at all
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QtSingleApplication app("rowseed", argc, argv);
    app.setApplicationName(DefinitionHolder::SETTINGS_NAME);
    app.setApplicationDisplayName(DefinitionHolder::NAME);
    app.setApplicationVersion(DefinitionHolder::VERSION);
    app.setOrganizationName(DefinitionHolder::COMPANY);
    app.setOrganizationDomain(DefinitionHolder::DOMAIN_NAME);
    app.setWindowIcon(QIcon(":/images/icons/rowseed.png"));

    //only one instance allowed
    if (app.sendMessage("Wake up!"))
        return 0;

    //setup translations
    QTranslator qtTranslator;
    qtTranslator.load("qt_" + QLocale::system().name(),
                      ":/languages");
    app.installTranslator(&qtTranslator);
    QTranslator myappTranslator;
    myappTranslator.load("rowseed_" + QLocale::system().name(), ":/languages");
    app.installTranslator(&myappTranslator);

    applyMaterialTheme(app);

    // The single-instance lock belongs to this process. Reopen only the
    // window and database when switching workspaces, including after restore.
    WorkspaceSocket workspace;
    std::unique_ptr<MainWindow> window;
    std::function<void()> reopen;
    reopen = [&] {
        app.setActivationWindow(nullptr, false);
        window.reset();
        window = std::make_unique<MainWindow>();
        auto *w = window.get();
        QObject::connect(&workspace, &WorkspaceSocket::preparingWrite, w, [w] { w->setFocus(); });
        QObject::connect(&workspace, &WorkspaceSocket::workspaceChanged, w, &MainWindow::refreshWorkspace);
        w->show();
        app.setActivationWindow(w);
        QObject::connect(window.get(), &MainWindow::workspaceSwitchRequested, &app, reopen, Qt::QueuedConnection);
    };
    reopen();

    return app.exec();
}
