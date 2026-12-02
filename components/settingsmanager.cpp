/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "settingsmanager.h"
#include "../utils/definitionholder.h"

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QByteArray>
#include <QtCore/QSettings>
#include <QtCore/QVariant>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

SettingsManager::SettingsManager()
{
    if (DefinitionHolder::WIN_PORTABLE) {
        m_settings = new QSettings("portable_data/settings.ini", QSettings::IniFormat);
    } else {
        m_settings = new QSettings();
    }
}

SettingsManager::~SettingsManager()
{
    delete m_settings;
}

void SettingsManager::saveGeometry(const QString &objectName, const QByteArray &geometry)
{
    m_settings->beginGroup(objectName);
    m_settings->setValue("geometry", geometry);
    m_settings->endGroup();
}

QByteArray SettingsManager::restoreGeometry(const QString &objectName) const
{
    QByteArray g;

    m_settings->beginGroup(objectName);
    g = m_settings->value("geometry").toByteArray();
    m_settings->endGroup();

    return g;
}

void SettingsManager::saveState(const QString &objectName, const QByteArray &state)
{
    m_settings->beginGroup(objectName);
    m_settings->setValue("state", state);
    m_settings->endGroup();
}

QByteArray SettingsManager::restoreState(const QString &objectName) const
{
    QByteArray s;

    m_settings->beginGroup(objectName);
    s = m_settings->value("state").toByteArray();
    m_settings->endGroup();

    return s;
}

void SettingsManager::saveProperty(const QString &propertyName, const QString &objectName,
                                   const QVariant &value)
{
    m_settings->beginGroup(objectName);
    m_settings->setValue(propertyName, value);
    m_settings->endGroup();
}


QVariant SettingsManager::restoreProperty(const QString &propertyName, const QString &objectName) const
{
    QVariant v;

    m_settings->beginGroup(objectName);
    v = m_settings->value(propertyName);
    m_settings->endGroup();

    return v;
}

void SettingsManager::removeAllSettings()
{
    m_settings->clear();
}

void SettingsManager::deleteObjectProperties(const QString &objectName)
{
    m_settings->remove(objectName);
}

void SettingsManager::duplicateObjectProperties(const QString &originalObjectName,
                                                const QString &duplicateObjectName)
{
    QHash<QString, QVariant> originalProperties;
    m_settings->beginGroup(originalObjectName);
    QStringList originalKeys = m_settings->allKeys();
    foreach (QString key, originalKeys) {
        originalProperties.insert(key, m_settings->value(key));
    }
    m_settings->endGroup();

    m_settings->beginGroup(duplicateObjectName);
    QHash<QString, QVariant>::const_iterator it;
    for (it = originalProperties.begin(); it != originalProperties.end(); ++it) {
        m_settings->setValue(it.key(), it.value());
    }
    m_settings->endGroup();
}

void SettingsManager::saveSoftwareBuild()
{
    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    m_settings->setValue("build", DefinitionHolder::SOFTWARE_BUILD);
    m_settings->endGroup();
}

int SettingsManager::restoreSoftwareBuild() const
{
    int i;

    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    i = m_settings->value("build", 0).toInt(); //0 means no previous software launch
    m_settings->endGroup();

    //return current build if no build was saved
    return (i > 0) ? i : DefinitionHolder::SOFTWARE_BUILD;
}

bool SettingsManager::isFirstTimeStart() const
{
    int i;

    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    i = m_settings->value("build", 0).toInt(); //0 means no previous software launch
    m_settings->endGroup();

    return i == 0;
}

void SettingsManager::saveViewMode(int mode)
{
    m_settings->beginGroup("mainWindow");
    m_settings->setValue("viewMode", mode);
    m_settings->endGroup();
}

int SettingsManager::restoreViewMode() const
{
    int i;

    m_settings->beginGroup("mainWindow");
    i = m_settings->value("viewMode", 0).toInt(); //0 is form view
    m_settings->endGroup();

    return i;
}

void SettingsManager::saveLastUsedRecord(int row)
{
    m_settings->beginGroup("mainWindow");
    m_settings->setValue("lastUsedRecord", row);
    m_settings->endGroup();
}

int SettingsManager::restoreLastUsedRecord()
{
    int i;

    m_settings->beginGroup("mainWindow");
    i = m_settings->value("lastUsedRecord", -1).toInt(); //-1 means invalid
    m_settings->endGroup();

    return i;
}

void SettingsManager::saveCheckUpdates(bool b)
{
    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    m_settings->setValue("checkUpdates", b);
    m_settings->endGroup();
}

bool SettingsManager::restoreCheckUpdates()
{
    bool b;

    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    b = m_settings->value("checkUpdates", false).toBool();
    m_settings->endGroup();

    return b;
}

bool SettingsManager::restoreUserConfirmedAutoUpdateChecks() const
{
    bool wasAsked;

    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    wasAsked = m_settings->value("userConfirmUpdatesCheck", false).toBool();
    m_settings->endGroup();

    return wasAsked;
}

void SettingsManager::saveUserConfirmedAutoUpdateChecks(const bool wasAsked)
{
    m_settings->beginGroup(DefinitionHolder::SETTINGS_NAME.toLower());
    m_settings->setValue("userConfirmUpdatesCheck", wasAsked);
    m_settings->endGroup();
}

void SettingsManager::saveCustomDatabaseDir(const QString &dbDir)
{
    m_settings->beginGroup("database");
    m_settings->setValue("customDirectory", dbDir);
    m_settings->endGroup();
}

QString SettingsManager::restoreCustomDatabaseDir()
{
    QString d;

    m_settings->beginGroup("database");
    d = m_settings->value("customDirectory").toString();
    m_settings->endGroup();

    return d;
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------
