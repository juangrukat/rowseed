/**
  * \class SettingsManager
  * \brief The settings manager is used to handle
  *        saving and restoring of local application settings,
  *        such as widget geometries, app preferences and more.
  * \author Giorgio Wicklein - GIOWISYS Software
  * \date 09/06/2012
  */

#ifndef SETTINGSMANAGER_H
#define SETTINGSMANAGER_H


//-----------------------------------------------------------------------------
// Headers
//-----------------------------------------------------------------------------

#include <QtCore/QtGlobal>
#include <QtCore/QHash>
#include <QStringList>


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------

class QString;
class QByteArray;
class QSettings;
class QVariant;
class QDate;
class QDateTime;


//-----------------------------------------------------------------------------
// SettingsManager
//-----------------------------------------------------------------------------

class SettingsManager
{
public:
    SettingsManager();
    ~SettingsManager();

    /** Save the geometry property for the given object name */
    void saveGeometry(const QString& objectName, const QByteArray& geometry);

    /** Restore the geometry property for the specified object */
    QByteArray restoreGeometry(const QString& objectName) const;

    /**
      * Save the state property (dock, toolbars, etc...)
      * for the given object name
      */
    void saveState(const QString& objectName, const QByteArray& state);

    /** Restore the state property for the specified object */
    QByteArray restoreState(const QString& objectName) const;

    /** Save the state of a property
      * @param propertyName - the key name
      * @param objectName - the object that holds the property
      * @param value - the value to store
      */
    void saveProperty(const QString& propertyName, const QString& objectName,
                      const QVariant& value);

    /** Restore the state of a property
      * @param propertyName - the key name
      * @param objectName - the object that holds the property
      * @return the stored value
      */
    QVariant restoreProperty(const QString& propertyName,
                             const QString& objectName) const;

    /** Delete all saved properties */
    void removeAllSettings();

    /** Delete group/object including all keys/properties */
    void deleteObjectProperties(const QString &objectName);

    /**
     * @brief Duplicate all properties
     * @param originalObjectName - object to duplicate
     * @param duplicateObjectName - new name for duplicate
     */
    void duplicateObjectProperties(const QString &originalObjectName,
                                   const QString &duplicateObjectName);

    /** Store the current software version (build) */
    void saveSoftwareBuild();

    /** Retrive the last saved software build (version) */
    int restoreSoftwareBuild() const;

    /** If it is the first time the app is started */
    bool isFirstTimeStart() const;

    /** Save the specified int as MainWindow's view mode */
    void saveViewMode(int mode);

    /** Restore MainWindow's view mode */
    int restoreViewMode() const;

    /** Save last used record (row) of current collection */
    void saveLastUsedRecord(int row);

    /** Restore last used record (row) of current collection */
    int restoreLastUsedRecord();

    /** Save state on check updates at startup */
    void saveCheckUpdates(bool b);

    /** Check updates automatically at startup */
    bool restoreCheckUpdates();

    /** Return whether user already confirmed updates checking */
    bool restoreUserConfirmedAutoUpdateChecks() const;

    /** Set whether user already confirmed updates checking */
    void saveUserConfirmedAutoUpdateChecks(const bool wasAsked);

    /** Save custom database directory */
    void saveCustomDatabaseDir(const QString &dbDir);

    /** Restore custom database directory */
    QString restoreCustomDatabaseDir();

private:
    QSettings *m_settings;
};

#endif // SETTINGSMANAGER_H
