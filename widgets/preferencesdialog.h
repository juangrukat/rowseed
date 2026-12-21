/**
  * \class PreferencesDialog
  * \brief This dialog is used to edit application settings.
  * \author Giorgio Wicklein - GIOWISYS Software
  * \date 16/09/2012
  */

#ifndef PREFERENCESDIALOG_H
#define PREFERENCESDIALOG_H


//-----------------------------------------------------------------------------
// Headers
//-----------------------------------------------------------------------------

#include <QtWidgets/QDialog>


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------

namespace Ui {
class PreferencesDialog;
}

class SettingsManager;
class QCheckBox;


//-----------------------------------------------------------------------------
// PreferencesDialog
//-----------------------------------------------------------------------------

class PreferencesDialog : public QDialog
{
    Q_OBJECT
    
public:
    explicit PreferencesDialog(QWidget *parent = nullptr);
    ~PreferencesDialog();

    /** Jump to a category page by its sidebar label (e.g. "Browser Capture", "AI & MCP") */
    void selectCategory(const QString &label);

    /** Return whether the software reset button was clicked */
    bool softwareResetActivated();

    /** Return whether the appearence config changed */
    bool appearanceChanged();

    /** Return wheter the database path was changed */
    bool databasePathChanged();

private slots:
    void currentCategoryChanged();
    void updatesComboBoxChanged();
    void softwareResetButtonClicked();
    void themeComboBoxChanged();
    void formViewColorComboChanged();
    void formViewFontSizeComboChanged();
    void formViewFontComboChanged();
    void unusedSpaceStrategyComboChanged();
    void tableViewRowSizeSpinChanged();
    void columnWidthComboChanged();
    void cacheImagesTableViewCheckBoxChanged();
    void hideImagesTableViewCheckBoxChanged();
    void revealDbPathButtonClicked();
    void browseDbPathButtonClicked();
    void resetDbPathButtonClicked();
    
private:
    void initSettings();
    void loadSettings();
    void updateDatabasePath();

    Ui::PreferencesDialog *ui;
    SettingsManager *m_settingsManager;
    QCheckBox *m_autoBackupCheckBox;
    bool m_softwareReset;
    bool m_appearanceChanged;
    bool m_databasePathChanged;
};

#endif // PREFERENCESDIALOG_H
