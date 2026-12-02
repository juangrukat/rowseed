/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "comboboxfieldwizard.h"
#include <QMessageBox>
#include "ui_comboboxfieldwizard.h"

#include "../../components/metadataengine.h"
#include "../../components/databasemanager.h"
#include "../../utils/metadatapropertiesparser.h"

#include <QtSql/QSqlQuery>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QVBoxLayout>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

ComboboxFieldWizard::ComboboxFieldWizard(const QString &fieldName,
                                         QWidget *parent,
                                         AbstractFieldWizard::EditMode editMode) :
    AbstractFieldWizard(fieldName, parent, editMode),
    ui(new Ui::ComboboxFieldWizard),
    m_default(-1)
{
    ui->setupUi(this);

    m_multiSelectCheckBox = new QCheckBox(tr("Allow multiple selections (Tags)"), this);
    m_colorCodedCheckBox = new QCheckBox(tr("Color-code choices"), this);
    if (auto *vbox = qobject_cast<QVBoxLayout *>(layout())) {
        auto *opts = new QHBoxLayout;
        opts->addWidget(m_multiSelectCheckBox);
        opts->addWidget(m_colorCodedCheckBox);
        opts->addStretch();
        vbox->insertLayout(qMax(0, vbox->count() - 2), opts);
    }

    connect(ui->backButton, SIGNAL(clicked()),
            this, SIGNAL(backSignal()));
    connect(ui->finishButton, SIGNAL(clicked()),
            this, SIGNAL(finishSignal()));
    connect(ui->addItemButton, SIGNAL(clicked()),
            this, SLOT(addItemButtonClicked()));
    connect(ui->renameItemButton, SIGNAL(clicked()),
            this, SLOT(renameItemButtonClicked()));
    connect(ui->removeItemButton, SIGNAL(clicked()),
            this, SLOT(removeItemButtonClicked()));
    connect(ui->itemsListWidget, SIGNAL(itemSelectionChanged()),
            this, SLOT(updateListButtons()));
    connect(ui->itemsListWidget, SIGNAL(itemChanged(QListWidgetItem*)),
            this, SLOT(updateFinishButton()));
    connect(ui->itemsListWidget, SIGNAL(itemChanged(QListWidgetItem*)),
            this, SLOT(updateDefaultComboBox()));
    connect(ui->defaultCombo, SIGNAL(activated(int)),
            this, SLOT(defaultItemChanged()));
    connect(ui->clearDefaultButton, SIGNAL(clicked()),
            this, SLOT(clearDefaultItemSlot()));
}

ComboboxFieldWizard::~ComboboxFieldWizard()
{
    delete ui;
}

void ComboboxFieldWizard::getFieldProperties(QString &displayProperties,
                                         QString &editProperties,
                                         QString &triggerProperties)
{
    //create display properties metadata string
    if (ui->requiredFieldCheckBox->isChecked())
        displayProperties.append("markEmpty:1;");
    if (m_multiSelectCheckBox->isChecked())
        displayProperties.append("multiSelect:1;");
    if (m_colorCodedCheckBox->isChecked())
        displayProperties.append("colorCoded:1;");
    //item list
    QStringList items;
    int size = ui->itemsListWidget->count();
    for (int i = 0; i < size; i++) {
        QListWidgetItem *it = ui->itemsListWidget->item(i);
        if (it->isHidden())
            continue;
        QString s = it->text();
        //replace some escape codes
        s.replace(",", "\\comma");
        s.replace(":", "\\colon");
        s.replace(";", "\\semicolon");
        s.replace("\"", "\\doublequote");
        s.replace("'", "\\singlequote");
        items.append(s);
    }
    displayProperties.append("items:" + items.join(',') + ";");
    //default
    if (ui->defaultCombo->currentIndex() != -1) {
        displayProperties.append("default:" +
                                 QString::number(
                                     ui->defaultCombo->currentIndex()));
    }

    //create edit properties metadata string
    //nothing for now
    Q_UNUSED(editProperties);

    //create trigger properties metadata string
    //nothing for now
    Q_UNUSED(triggerProperties);
}

void ComboboxFieldWizard::loadField(const int fieldId, const int collectionId)
{
    AbstractFieldWizard::loadField(fieldId, collectionId);

    MetadataEngine *meta = &MetadataEngine::getInstance();

    //display properties
    QString displayProperties = meta->getFieldProperties(meta->DisplayProperty,
                                                         fieldId, collectionId);
    MetadataPropertiesParser displayParser(displayProperties);
    if (displayParser.getValue("markEmpty") == "1")
        ui->requiredFieldCheckBox->setChecked(true);
    if (displayParser.getValue("multiSelect") == "1")
        m_multiSelectCheckBox->setChecked(true);
    if (displayParser.getValue("colorCoded") == "1")
        m_colorCodedCheckBox->setChecked(true);
    //get items
    if (displayProperties.size()) {
        QStringList items = displayParser.getValue("items")
                .split(',', QString::SkipEmptyParts);
        foreach (QString s, items) {
            //replace some escape codes
            s.replace("\\comma", ",");
            s.replace("\\colon", ":");
            s.replace("\\semicolon", ";");
            s.replace("\\doublequote", "\"");
            s.replace("\\singlequote", "'");
            QListWidgetItem *item = new QListWidgetItem(s,
                                                        ui->itemsListWidget);
            item->setFlags(item->flags() | Qt::ItemIsEditable);
        }
    }
    //default
    QString defaultValueString = displayParser.getValue("default");
    if (!defaultValueString.isEmpty()) {
        m_default = defaultValueString.toInt();
    }

    updateDefaultComboBox();
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void ComboboxFieldWizard::updateFinishButton()
{
    bool enabled = ui->itemsListWidget->count();

    ui->finishButton->setEnabled(enabled);
}

void ComboboxFieldWizard::updateListButtons()
{
    bool hasSelection = ui->itemsListWidget->selectedItems().size() > 0;

    ui->renameItemButton->setEnabled(hasSelection);
    ui->removeItemButton->setEnabled(hasSelection);
}

void ComboboxFieldWizard::addItemButtonClicked()
{
    QListWidgetItem *item = new QListWidgetItem(tr("New item"),
                                                ui->itemsListWidget);
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    ui->itemsListWidget->editItem(
                ui->itemsListWidget->item(
                    ui->itemsListWidget->count()-1));

    updateDefaultComboBox();
}

void ComboboxFieldWizard::renameItemButtonClicked()
{
    if (!ui->itemsListWidget->selectedItems().size())
        return;

    QListWidgetItem *item = ui->itemsListWidget->currentItem();
    ui->itemsListWidget->editItem(item);
}

void ComboboxFieldWizard::removeItemButtonClicked()
{
    if (!ui->itemsListWidget->selectedItems().size())
        return;

    int itemId = ui->itemsListWidget->currentRow();

    //only if in editing mode
    if (m_currentEditMode == AbstractFieldWizard::ModifyEditMode) {
        MetadataEngine *meta = &MetadataEngine::getInstance();
        int collectionId = m_collectionId;
        int fieldId = m_fieldId;
        QString tableName = meta->getTableName(collectionId);
        m_pendingSqlStatements.append(
                    QString("UPDATE \"%1\" SET \"%2\"=NULL WHERE \"%2\"=%3")
                    .arg(tableName).arg(fieldId).arg(itemId));
    }
    //hide item from list (but don't remove, otherwise item ids gets messed up)
    QListWidgetItem *item = ui->itemsListWidget->item(itemId);
    item->setHidden(true);

    updateDefaultComboBox();
}

void ComboboxFieldWizard::updateDefaultComboBox()
{
    ui->defaultCombo->clear();

    int defaultIndex = -1;
    int size = ui->itemsListWidget->count();
    int j = 0;
    for (int i = 0; i < size; i++) {
        QListWidgetItem *item = ui->itemsListWidget->item(i);
        if (!item->isHidden()) {
            ui->defaultCombo->addItem(item->text());
            if (i == m_default)
                defaultIndex = j;
            j++;
        }
    }

    ui->defaultCombo->setCurrentIndex(defaultIndex);
}

void ComboboxFieldWizard::defaultItemChanged()
{
    //only if in editing mode
    if (m_currentEditMode == AbstractFieldWizard::ModifyEditMode) {
        MetadataEngine *meta = &MetadataEngine::getInstance();

        int collectionId = m_collectionId;
        int fieldId = m_fieldId;
        QString tableName = meta->getTableName(collectionId);

        if (m_default != -1) {
            //Since default changed, set all NULL values to the old default
            //and new records with NULL (default) will use the new value
            m_pendingDefaultSqlStatement =
                    QString("UPDATE \"%1\" SET \"%2\"=%3 WHERE \"%2\" IS NULL")
                    .arg(tableName).arg(fieldId).arg(m_default);
        }
    }

    m_default = ui->defaultCombo->currentIndex();
}

void ComboboxFieldWizard::clearDefaultItemSlot()
{
    //only if in editing mode
    if (m_currentEditMode == AbstractFieldWizard::ModifyEditMode) {
        MetadataEngine *meta = &MetadataEngine::getInstance();

        int collectionId = m_collectionId;
        int fieldId = m_fieldId;
        QString tableName = meta->getTableName(collectionId);

        if (m_default != -1) {
            //Since default changed, set all NULL values to the old default
            //and new records with NULL (default) will use the new value
            m_pendingDefaultSqlStatement =
                    QString("UPDATE \"%1\" SET \"%2\"=%3 WHERE \"%2\" IS NULL")
                    .arg(tableName).arg(fieldId).arg(m_default);
        }
    }

    m_default = -1;
    ui->defaultCombo->setCurrentIndex(-1);
}

bool ComboboxFieldWizard::applyFieldChanges()
{
    QStringList statements = m_pendingSqlStatements;
    if (!m_pendingDefaultSqlStatement.isEmpty())
        statements.prepend(m_pendingDefaultSqlStatement);
    if (statements.isEmpty())
        return true;

    QSqlDatabase db = DatabaseManager::getInstance().getDatabase();
    if (db.transaction()) {
        QSqlQuery query(db);
        for (const QString &statement : statements) {
            if (!query.exec(statement)) {
                db.rollback();
                QMessageBox::warning(this, tr("Pick list"), tr("Could not update the existing choices."));
                return false;
            }
        }
        if (db.commit())
            return true;
        db.rollback();
    }
    QMessageBox::warning(this, tr("Pick list"), tr("Could not save the changes to existing choices."));
    return false;
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------
