#ifndef TESTWORKSPACE_H
#define TESTWORKSPACE_H

#include "../components/databasemanager.h"
#include "../components/metadataengine.h"
#include "../components/settingsmanager.h"

#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>

class TestWorkspace
{
public:
    bool initialize()
    {
        if (!m_directory.isValid())
            return false;

        QCoreApplication::setOrganizationName("RowseedTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_directory.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_directory.path());

        SettingsManager settings;
        settings.saveCustomDatabaseDir(m_directory.path());
        return settings.restoreCustomDatabaseDir() == m_directory.path();
    }

    ~TestWorkspace()
    {
        MetadataEngine::destroy();
        DatabaseManager::destroy();
    }

private:
    QTemporaryDir m_directory;
};

#endif
