/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "abstractfieldwizard.h"
#include "../../components/undocommands.h"
#include "../../components/databasemanager.h"
#include "../../utils/formwidgetvalidator.h"
#include "../../utils/cascadechoices.h"
#include "../../utils/metadatapropertiesparser.h"
#include <QMessageBox>
#include <QSqlError>
#include <QSqlQuery>
#include "../mainwindow.h"

#include <QUndoCommand>
#include <QUndoStack>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

AbstractFieldWizard::AbstractFieldWizard(const QString &fieldName,
                                         QWidget *parent,
                                         EditMode editMode) :
    QWidget(parent), m_fieldId(-1), m_collectionId(0),
    m_fieldName(fieldName), m_currentEditMode(editMode)
{
}

AbstractFieldWizard::~AbstractFieldWizard()
{

}

void AbstractFieldWizard::loadField(const int fieldId, const int collectionId)
{
    m_fieldId = fieldId;
    m_collectionId = collectionId;
}

bool AbstractFieldWizard::createField(MetadataEngine::FieldType fieldType,
                                      EditMode mode, bool strict)
{
    MetadataEngine *meta = &MetadataEngine::getInstance();
    int fieldId = m_fieldId;
    QString displayProperties;
    QString editProperties;
    QString triggerProperties;

    //if mode is modify field,
    //keep old properties for undo
    QString oldDisplayProperties;
    QString oldEditProperties;
    QString oldTriggerProperties;
    QString oldFieldName;

    //collection id must be valid, if not specified
    if (m_collectionId == 0)
        m_collectionId = MetadataEngine::getInstance().getCurrentCollectionId();

    //get field properties
    getFieldProperties(displayProperties,
                       editProperties,
                       triggerProperties);

    if (strict)
        editProperties.append("strict:1;");

    if (mode == ModifyEditMode && (strict || CascadeChoices::enabled(displayProperties))) {
        QSqlQuery rows(DatabaseManager::getInstance().getDatabase());
        const QString table = meta->getTableName(m_collectionId);
        if (!rows.exec(QString("SELECT _id, \"%1\" FROM \"%2\" ORDER BY _id")
                       .arg(fieldId).arg(table))) {
            QMessageBox::warning(this, tr("Strict mode"), tr("Could not check existing records."));
            return false;
        }
        while (rows.next()) {
            const auto reason = FormWidgetValidator::strictError(fieldType, rows.value(1),
                                                                editProperties, displayProperties);
            if (!reason.isEmpty()) {
                QMessageBox box(QMessageBox::Warning, tr("Strict mode"),
                                tr("Correct record ID %1 in field “%2” before saving this rule. %3")
                                .arg(rows.value(0).toString(), m_fieldName, reason),
                                QMessageBox::Ok, this);
                box.setTextFormat(Qt::PlainText);
                box.exec();
                return false;
            }
        }
        if (rows.lastError().isValid()) {
            QMessageBox::warning(this, tr("Strict mode"), tr("Could not finish checking existing records."));
            return false;
        }
    }

    if (!applyFieldChanges())
        return false;

    if (mode == AbstractFieldWizard::NewEditMode) {
        fieldId = meta->createField(m_fieldName, fieldType, displayProperties,
                                    editProperties, triggerProperties);
    } else if (mode == AbstractFieldWizard::ModifyEditMode) {
        //save old properties for undo
        oldDisplayProperties = meta->getFieldProperties(
                    MetadataEngine::DisplayProperty,
                    fieldId, m_collectionId);
        oldEditProperties = meta->getFieldProperties(
                    MetadataEngine::EditProperty,
                    fieldId, m_collectionId);
        oldTriggerProperties = meta->getFieldProperties(
                    MetadataEngine::TriggerProperty,
                    fieldId, m_collectionId);
        oldFieldName = meta->getFieldName(fieldId, m_collectionId);

        if (MetadataPropertiesParser(oldEditProperties).getValue("indexed")=="1"
            && MetadataPropertiesParser(displayProperties).getValue("secret")!="1"
            && MetadataPropertiesParser(editProperties).getValue("indexed")!="1")
            editProperties.append("indexed:1;");
        if (!meta->modifyField(fieldId, m_fieldName, displayProperties,
                               editProperties, triggerProperties)) return false;
    } else if (mode == AbstractFieldWizard::DuplicateEditMode) {
        fieldId = meta->createField(m_fieldName, fieldType, displayProperties,
                                    editProperties, triggerProperties);
    }

    if (fieldId <= 0)
        return false;

    //create undo action
    QUndoStack *stack = MainWindow::getUndoStack();
    if (stack) {
        QUndoCommand *command;

        if (mode == ModifyEditMode) {
            command = new ModFieldCommand(m_collectionId, fieldId,
                                          oldFieldName,
                                          oldDisplayProperties,
                                          oldEditProperties,
                                          oldTriggerProperties,
                                          m_fieldName,
                                          displayProperties,
                                          editProperties,
                                          triggerProperties);
        } else { //new or duplicate
            AddFieldCommand::FieldOperation op;
            if (mode == NewEditMode)
                op = AddFieldCommand::AddField;
            else
                op = AddFieldCommand::DuplicateField;
            command = new AddFieldCommand(m_collectionId, fieldId,
                                          op, m_fieldName, fieldType,
                                          displayProperties,
                                          editProperties,
                                          triggerProperties);
        }
        stack->push(command);
    }
    return true;
}

//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------
