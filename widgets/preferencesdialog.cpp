/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "preferencesdialog.h"
#include "mcpsetuppage.h"
#include "browsercapturepage.h"
#include "../components/recordreferences.h"
#include "ui_preferencesdialog.h"
#include "../components/settingsmanager.h"
#include "../components/databasemanager.h"
#include "../utils/definitionholder.h"
#include "../utils/materialtheme.h"

#include <QtWidgets/QApplication>

#include <QtWidgets/QSpinBox>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFontComboBox>
#include <QtGui/QDesktopServices>
#include <QtCore/QUrl>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

PreferencesDialog::PreferencesDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::PreferencesDialog),
    m_settingsManager(nullptr),
    m_softwareReset(false),
    m_appearanceChanged(false),
    m_databasePathChanged(false)
{
    ui->setupUi(this);
    resize(750, 560);
    ui->stackedWidget->addWidget(new McpSetupPage(QCoreApplication::applicationFilePath(), this));
    ui->listWidget->addItem(new QListWidgetItem(QIcon(":/images/icons/rowseed.png"), tr("AI & MCP")));

    ui->stackedWidget->addWidget(new BrowserCapturePage(QCoreApplication::applicationFilePath(), this));
    ui->listWidget->addItem(new QListWidgetItem(QIcon(":/images/icons/browser.png"), tr("Browser Capture")));

    auto *links = new QWidget(this);
    ui->stackedWidget->addWidget(links);
    ui->listWidget->addItem(new QListWidgetItem(QIcon(":/images/icons/rowseed.png"), tr("References")));
    auto *layout = new QVBoxLayout(links);
    auto *intro = new QLabel(tr("<b>Record references</b><br><br>"
        "Use Edit → Copy Record References, or ask your assistant to compare records by title, for example "
        "<i>flowers db red rose 1; tree db oak; animal db dog</i>.<br><br>"
        "<b>Additional databases</b><br>"
        "Link another Rowseed data.db file to allow connected MCP clients to look up its records by name "
        "or reference. Linked records are read-only in this lookup. Unlinking keeps the file."), links);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto *files = new QListWidget(links);
    files->addItems(RecordReferences::databases());
    layout->addWidget(files);
    auto *buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    auto *add = new QPushButton(tr("Link database…"), links);
    auto *remove = new QPushButton(tr("Unlink"), links);
    add->setAutoDefault(false);
    remove->setAutoDefault(false);
    remove->setEnabled(false);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    connect(files, &QListWidget::currentRowChanged, this, [remove](int row) { remove->setEnabled(row >= 0); });
    connect(add, &QPushButton::clicked, this, [this, files] {
        const auto path = QFileDialog::getOpenFileName(this, tr("Link Rowseed database"), {},
                                                       tr("Rowseed databases (*.db *.sqlite *.sqlite3)"));
        if (path.isEmpty())
            return;
        if (!RecordReferences::linkDatabase(path)) {
            QMessageBox::warning(this, tr("Cannot link database"),
                                 tr("Choose a readable Rowseed database other than the current or already linked files."));
            return;
        }
        files->clear();
        files->addItems(RecordReferences::databases());
    });
    connect(remove, &QPushButton::clicked, this, [files] {
        if (files->currentItem()) {
            RecordReferences::unlinkDatabase(files->currentItem()->text());
            delete files->takeItem(files->currentRow());
        }
    });

    //init
    ui->listWidget->setCurrentRow(0);
    m_settingsManager = new SettingsManager;

    //setup widgets
    m_autoBackupCheckBox = new QCheckBox(tr("Back up every 24 hours while open and on quit"), ui->groupBox_5);
    if (auto *grid = qobject_cast<QGridLayout *>(ui->groupBox_5->layout())) {
        grid->addWidget(m_autoBackupCheckBox, 2, 0, 1, 4);
        auto *keep = new QSpinBox(this);
        keep->setRange(1,365);
        const int n = m_settingsManager->restoreProperty("retention","backup").toInt();
        keep->setValue(n > 0 ? n : 5);
        keep->setPrefix(tr("Keep "));
        keep->setSuffix(tr(" snapshots"));
        connect(keep,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int value) {
            m_settingsManager->saveProperty("retention","backup",value);
        });
        auto *choose = new QPushButton(tr("Backup folder…"),this);
        auto *reset = new QPushButton(tr("Use local backups"),this);
        auto *path = new QLabel(this);
        path->setWordWrap(true);
        path->setTextFormat(Qt::PlainText);
        auto update = [this,path] {
            const auto location = m_settingsManager->restoreProperty("destination","backup").toString();
            path->setText(location.isEmpty() ? tr("Local backups share the workspace drive. Choose another drive for disk failure protection.") : location);
        };
        update();
        connect(choose,&QPushButton::clicked,this,[this,update] {
            const auto dir = QFileDialog::getExistingDirectory(this,tr("Choose backup folder"));
            if (dir.isEmpty()) return;
            m_settingsManager->saveProperty("destination","backup",dir);
            update();
        });
        connect(reset,&QPushButton::clicked,this,[this,update] {
            m_settingsManager->saveProperty("destination","backup",QString());
            update();
        });
        grid->addWidget(keep,3,0);
        grid->addWidget(choose,3,1);
        grid->addWidget(reset,3,2,1,2);
        grid->addWidget(path,4,0,1,4);
    }
    initSettings();

    //load settings
    loadSettings();

    //connections
    connect(ui->closeButton, SIGNAL(clicked()),
            this, SLOT(accept()));
    connect(ui->listWidget, SIGNAL(currentRowChanged(int)),
            this, SLOT(currentCategoryChanged()));
    connect(ui->updatesComboBox, SIGNAL(activated(int)),
            this, SLOT(updatesComboBoxChanged()));
    connect(ui->softwareResetButton, SIGNAL(clicked()),
            this, SLOT(softwareResetButtonClicked()));
    connect(ui->themeComboBox, SIGNAL(activated(int)),
            this, SLOT(themeComboBoxChanged()));
    connect(ui->formViewColorCombo, SIGNAL(activated(int)),
            this, SLOT(formViewColorComboChanged()));
    connect(ui->formViewFontSizeComboBox, SIGNAL(activated(int)),
            this, SLOT(formViewFontSizeComboChanged()));
    connect(ui->formViewFontCombo, &QFontComboBox::currentTextChanged,
            this, &PreferencesDialog::formViewFontComboChanged);
    connect(ui->unusedSpaceStrategyComboBox, SIGNAL(activated(int)),
            this, SLOT(unusedSpaceStrategyComboChanged()));
    connect(ui->tableRowSizeSpinBox, SIGNAL(editingFinished()),
            this, SLOT(tableViewRowSizeSpinChanged()));
    connect(ui->columnWidthComboBox, SIGNAL(activated(int)),
            this, SLOT(columnWidthComboChanged()));
    connect(ui->cacheImagesTableViewCheckBox, SIGNAL(stateChanged(int)),
            this, SLOT(cacheImagesTableViewCheckBoxChanged()));
    connect(ui->hideImagesTableViewCheckBox, &QCheckBox::toggled,
            this, &PreferencesDialog::hideImagesTableViewCheckBoxChanged);
    connect(ui->revealDbPathButton, SIGNAL(clicked(bool)),
            this, SLOT(revealDbPathButtonClicked()));
    connect(ui->browseDbPathButton, SIGNAL(clicked(bool)),
            this, SLOT(browseDbPathButtonClicked()));
    connect(ui->resetDbPathButton, SIGNAL(clicked(bool)),
            this, SLOT(resetDbPathButtonClicked()));
    connect(m_autoBackupCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        m_settingsManager->saveProperty("autoBackupOnQuit", "backup", checked);
    });
#ifndef Q_OS_MACOS
    ui->revealDbPathButton->setText(tr("Open Folder"));
#endif

    if (DefinitionHolder::APP_STORE) {
        //disable updates
        ui->updateGroupBox->setEnabled(false);
    }
}

PreferencesDialog::~PreferencesDialog()
{
    delete ui;

    if (m_settingsManager)
        delete m_settingsManager;
}

void PreferencesDialog::selectCategory(const QString &label)
{
    for (int i = 0; i < ui->listWidget->count(); ++i) {
        if (ui->listWidget->item(i)->text() == label) {
            ui->listWidget->setCurrentRow(i);
            return;
        }
    }
}

bool PreferencesDialog::softwareResetActivated()
{
    return m_softwareReset;
}

bool PreferencesDialog::appearanceChanged()
{
    return m_appearanceChanged;
}

bool PreferencesDialog::databasePathChanged()
{
    return m_databasePathChanged;
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void PreferencesDialog::currentCategoryChanged()
{
    ui->stackedWidget->setCurrentIndex(ui->listWidget->currentRow());
}

void PreferencesDialog::updatesComboBoxChanged()
{
    m_settingsManager->saveCheckUpdates(
                ui->updatesComboBox->currentIndex() == 0);
}

void PreferencesDialog::softwareResetButtonClicked()
{
    m_softwareReset = true;
    accept();
}

void PreferencesDialog::themeComboBoxChanged()
{
    static const QStringList modes = {"system", "light", "dark"};
    const int index = ui->themeComboBox->currentIndex();
    const QString mode = (index >= 0 && index < modes.size()) ? modes.at(index) : QString("system");
    m_settingsManager->saveProperty("theme", "appearance", mode);
    if (qApp)
        applyMaterialTheme(*qApp, mode);
    m_appearanceChanged = true;
}

void PreferencesDialog::formViewColorComboChanged()
{
    int colorIndex = ui->formViewColorCombo->currentIndex();
    QString colorCode = ui->formViewColorCombo->itemData(colorIndex).toString();

    m_settingsManager->saveProperty("backgroundColor", "formView", colorCode);
    m_settingsManager->saveProperty("backgroundColorIndex", "formView", colorIndex);

    m_appearanceChanged = true;

#ifdef Q_OS_WIN
    static bool messageShown = false;
    if (!messageShown) { //show only once until restart
        QMessageBox::information(this, tr("Restart Required"),
                                 tr("Please restart %1 to apply the new background color")
                                 .arg(DefinitionHolder::NAME));
        messageShown = true;
    }
#endif
}

void PreferencesDialog::formViewFontSizeComboChanged()
{
    int fontSizeIndex = ui->formViewFontSizeComboBox->currentIndex();
    QString fontSizeString = ui->formViewFontSizeComboBox->currentText();

    m_settingsManager->saveProperty("fontSize", "formView", fontSizeString);
    m_settingsManager->saveProperty("fontSizeIndex", "formView", fontSizeIndex);

    m_appearanceChanged = true;
}

void PreferencesDialog::formViewFontComboChanged()
{
    QString fontString = ui->formViewFontCombo->currentText();
    m_settingsManager->saveProperty("fontFamily", "formView", fontString);

    m_appearanceChanged = true;
}

void PreferencesDialog::unusedSpaceStrategyComboChanged()
{
    bool pruneUnusedSpace = ui->unusedSpaceStrategyComboBox->currentIndex();
    m_settingsManager->saveProperty("pruneEmptyRowsCols", "formView", pruneUnusedSpace);

    if (pruneUnusedSpace) {
        QMessageBox::information(this, tr("Unused space"),
                                 tr("Already existing unused space will be removed the next time a field is rearranged."),
                                 QMessageBox::Ok);
    }

    m_appearanceChanged = true;
}

void PreferencesDialog::tableViewRowSizeSpinChanged()
{
    int rows = ui->tableRowSizeSpinBox->value();

    m_settingsManager->saveProperty("rowSize", "tableView", rows);

    m_appearanceChanged = true;
}

void PreferencesDialog::columnWidthComboChanged()
{
    int mode = ui->columnWidthComboBox->currentIndex();
    m_settingsManager->saveProperty("columnResizeMode", "tableView", mode);

    m_appearanceChanged = true;
}

void PreferencesDialog::cacheImagesTableViewCheckBoxChanged()
{
    bool b = ui->cacheImagesTableViewCheckBox->isChecked();

    m_settingsManager->saveProperty("cacheImages", "tableView", b);

    QMessageBox::information(this, tr("Restart required!"),
                             tr("A restart is required for this setting to take effect."),
                             QMessageBox::Ok);
}

void PreferencesDialog::hideImagesTableViewCheckBoxChanged()
{
    bool b = ui->hideImagesTableViewCheckBox->isChecked();

    m_settingsManager->saveProperty("hideImages", "tableView", b);

    QMessageBox::information(this, tr("Restart required!"),
                             tr("A restart is required for this setting to take effect."),
                             QMessageBox::Ok);
}

void PreferencesDialog::revealDbPathButtonClicked()
{
    QString dirPath = ui->dbPathLineEdit->text().trimmed();
    if (dirPath.isEmpty()) {
        dirPath = QFileInfo(DatabaseManager::getInstance().getDatabasePath()).dir().path();
    }
    if (!dirPath.isEmpty()) {
        QDir().mkpath(dirPath);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath));
    }
}

void PreferencesDialog::browseDbPathButtonClicked()
{
    QString currentDbPath;
    if (!ui->dbPathLineEdit->text().isEmpty()) {
        currentDbPath = ui->dbPathLineEdit->text();
    } else {
        currentDbPath = QFileInfo(DatabaseManager::getInstance()
                                  .getDatabasePath()).dir().path();
    }

    QString newPath = QFileDialog::getExistingDirectory(this,
                                                        tr("Select database directory"),
                                                        currentDbPath,
                                                        QFileDialog::ShowDirsOnly
                                                        | QFileDialog::DontResolveSymlinks);
    if (!newPath.isEmpty()) {
        ui->dbPathLineEdit->setText(newPath);
        ui->dbPathLineEdit->setEnabled(true);
        updateDatabasePath();
    }
}

void PreferencesDialog::resetDbPathButtonClicked()
{
    ui->dbPathLineEdit->clear();
    ui->dbPathLineEdit->setEnabled(false);
    updateDatabasePath();
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void PreferencesDialog::initSettings()
{
    //form view background color
    QMap<QString, QString> colorMap;
    colorMap.insert("AliceBlue", "#F0F8FF");
    colorMap.insert("AntiqueWhite", "#FAEBD7");
    colorMap.insert("Beige", "#F5F5DC");
    colorMap.insert("Gainsboro", "#DCDCDC");
    colorMap.insert("Lavender", "#E6E6FA");
    colorMap.insert("LightCyan", "#E0FFFF");
    colorMap.insert("LightGoldenRodYellow", "#FAFAD2");
    colorMap.insert("LightGrey", "#D3D3D3");
    colorMap.insert("LightGrey2", "#E0E0E0");
    colorMap.insert("LightSkyBlue", "#87CEFA");
    colorMap.insert("LightSteelBlue", "#B0C4DE");
    colorMap.insert("LightYellow", "#FFFFE0");
    colorMap.insert("MistyRose", "#FFE4E1");
    colorMap.insert("Plum", "#DDA0DD");
    colorMap.insert("PowderBlue", "#B0E0E6");
    colorMap.insert("SeaShell", "#FFF5EE");
    colorMap.insert("SkyBlue", "#87CEEB");
    colorMap.insert("Violet", "#EE82EE");

    QMap<QString, QString>::const_iterator i = colorMap.constBegin();
    while (i != colorMap.constEnd()) {
        QPixmap pixmap(64, 64);
        pixmap.fill(QColor(i.value()));
        ui->formViewColorCombo->addItem(QIcon(pixmap),
                                        i.key(),
                                        i.value());
        ++i;
    }

    ui->formViewFontCombo->setCurrentText("Default");
}

void PreferencesDialog::loadSettings()
{
    if (!m_settingsManager->restoreCheckUpdates())
        ui->updatesComboBox->setCurrentIndex(1);

    //database path
    QString dbPath = m_settingsManager->restoreCustomDatabaseDir();
    if (dbPath.isEmpty()) {
        dbPath = QFileInfo(DatabaseManager::getInstance()
                                          .getDatabasePath()).dir().path();
    }
    ui->dbPathLineEdit->setText(dbPath);
    const QVariant autoBak = m_settingsManager->restoreProperty("autoBackupOnQuit", "backup");
    m_autoBackupCheckBox->setChecked(autoBak.isValid() ? autoBak.toBool() : true);

    //color theme
    const QString theme = m_settingsManager->restoreProperty("theme", "appearance").toString();
    ui->themeComboBox->setCurrentIndex(theme == "dark" ? 2 : theme == "light" ? 1 : 0);

    //form view background color
    int colorCodeIndex = m_settingsManager->restoreProperty(
                "backgroundColorIndex", "formView").toInt();
    ui->formViewColorCombo->setCurrentIndex(colorCodeIndex);

    //form view font size
    int fontSizeIndex = m_settingsManager->restoreProperty(
                "fontSizeIndex", "formView").toInt();
    ui->formViewFontSizeComboBox->setCurrentIndex(fontSizeIndex);

    //form view font family
    QString fontFamily = m_settingsManager->restoreProperty(
                "fontFamily", "formView").toString();
    if (!fontFamily.isEmpty()) {
        ui->formViewFontCombo->setCurrentText(fontFamily);
    }

    //prune empty rows/cols in form view
    bool pruneEmptySpace = m_settingsManager->restoreProperty(
                "pruneEmptyRowsCols", "formView").toBool();
    ui->unusedSpaceStrategyComboBox->setCurrentIndex(pruneEmptySpace ? 1 : 0);

    //table view row size
    int tableRowSize =  m_settingsManager->restoreProperty(
                "rowSize", "tableView").toInt();
    if (tableRowSize) {
        ui->tableRowSizeSpinBox->setValue(tableRowSize);
    }

    //table view column resize mode
    int tableColumnWidthMode =  m_settingsManager->restoreProperty(
                "columnResizeMode", "tableView").toInt();
    if (tableColumnWidthMode) {
        ui->columnWidthComboBox->setCurrentIndex(tableColumnWidthMode);
    }

    //table view img caching
    bool cacheImg =  m_settingsManager->restoreProperty(
                "cacheImages", "tableView").toBool();
    ui->cacheImagesTableViewCheckBox->setChecked(cacheImg);

    //table view img hiding
    bool hideImg =  m_settingsManager->restoreProperty(
                "hideImages", "tableView").toBool();
    ui->hideImagesTableViewCheckBox->setChecked(hideImg);
}

void PreferencesDialog::updateDatabasePath()
{
    m_settingsManager->saveCustomDatabaseDir(ui->dbPathLineEdit->text());
    m_databasePathChanged = true;
}
