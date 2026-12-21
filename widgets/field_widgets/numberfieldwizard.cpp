/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "numberfieldwizard.h"
#include "ui_numberfieldwizard.h"

#include "../../components/metadataengine.h"
#include "../../utils/metadatapropertiesparser.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

NumberFieldWizard::NumberFieldWizard(const QString &fieldName,
                                     QWidget *parent,
                                     AbstractFieldWizard::EditMode editMode) :
    AbstractFieldWizard(fieldName, parent, editMode),
    ui(new Ui::NumberFieldWizard)
{
    ui->setupUi(this);

    ui->notationComboBox->addItem(tr("Currency"));
    ui->notationComboBox->addItem(tr("Percentage"));

    auto *extraBox = new QGroupBox(tr("Currency & Default Value"), this);
    auto *extraForm = new QFormLayout(extraBox);
    m_currencyLabel = new QLabel(tr("Currency symbol:"), extraBox);
    m_currencySymbolEdit = new QLineEdit("$", extraBox);
    m_currencySymbolEdit->setMaximumWidth(64);
    m_defaultValueEdit = new QLineEdit(extraBox);
    m_defaultValueEdit->setPlaceholderText(tr("Optional default for new records"));
    m_autoIncCheckBox = new QCheckBox(tr("Auto-increment on new records (1, 2, 3...)"), extraBox);
    extraForm->addRow(m_currencyLabel, m_currencySymbolEdit);
    extraForm->addRow(tr("Default value:"), m_defaultValueEdit);
    extraForm->addRow(m_autoIncCheckBox);
    if (auto *vbox = qobject_cast<QVBoxLayout *>(layout()))
        vbox->insertWidget(qMax(0, vbox->count() - 2), extraBox);

    connect(ui->backButton, SIGNAL(clicked()),
            this, SIGNAL(backSignal()));
    connect(ui->finishButton, SIGNAL(clicked()),
            this, SIGNAL(finishSignal()));
    connect(ui->notationComboBox, SIGNAL(currentIndexChanged(int)),
            this, SLOT(updateNotationBox()));

    updateNotationBox();
    ui->finishButton->setFocus();
}

NumberFieldWizard::~NumberFieldWizard()
{
    delete ui;
}

void NumberFieldWizard::setPreset(const QString &preset)
{
    if (preset == "currency") {
        ui->notationComboBox->setCurrentIndex(3);
        ui->precisionSpinBox->setValue(2);
    } else if (preset == "percentage") {
        ui->notationComboBox->setCurrentIndex(4);
        ui->precisionSpinBox->setValue(1);
    } else if (preset == "autonumber") {
        ui->notationComboBox->setCurrentIndex(0);
        m_autoIncCheckBox->setChecked(true);
    }
    updateNotationBox();
}

void NumberFieldWizard::getFieldProperties(QString &displayProperties,
                                           QString &editProperties,
                                           QString &triggerProperties)
{
    //create display properties metadata string
    if (ui->requiredFieldCheckBox->isChecked())
        displayProperties.append("markEmpty:1;");
    if (ui->markNegativeCheckBox->isChecked())
        displayProperties.append("markNegative:1;");
    displayProperties.append(QString("precision:%1;")
                             .arg(ui->precisionSpinBox->value()));
    //display mode
    QString displayMode;
    switch (ui->notationComboBox->currentIndex()) {
    case 0:
        displayMode = "auto";
        break;
    case 1:
        displayMode = "decimal";
        break;
    case 2:
        displayMode = "scientific";
        break;
    case 3:
        displayMode = "currency";
        break;
    case 4:
        displayMode = "percentage";
        break;
    default:
        displayMode = "auto";
        break;
    }
    displayProperties.append("displayMode:" + displayMode + ";");
    if (displayMode == "currency") {
        QString sym = m_currencySymbolEdit->text().trimmed();
        if (sym.isEmpty())
            sym = "$";
        sym.replace(":", "").replace(";", "");
        displayProperties.append("currencySymbol:" + sym + ";");
    }

    //create edit properties metadata string
    if (ui->requiredFieldCheckBox->isChecked())
        editProperties.append("noEmpty:1;");
    if (m_autoIncCheckBox->isChecked())
        editProperties.append("autoInc:1;");
    else if (!m_defaultValueEdit->text().trimmed().isEmpty()) {
        QString def = m_defaultValueEdit->text().trimmed();
        def.replace(":", "\\colon").replace(";", "\\semicolon");
        editProperties.append("defaultValue:" + def + ";");
    }

    //create trigger properties metadata string
    //nothing for now
    Q_UNUSED(triggerProperties);
}

void NumberFieldWizard::loadField(const int fieldId, const int collectionId)
{
    AbstractFieldWizard::loadField(fieldId, collectionId);

    MetadataEngine *meta = &MetadataEngine::getInstance();

    //display properties
    QString displayProperties = meta->getFieldProperties(meta->DisplayProperty,
                                                      fieldId, collectionId);
    MetadataPropertiesParser displayParser(displayProperties);
    if (displayParser.size()) {
        if (displayParser.getValue("markNegative") == "1")
            ui->markNegativeCheckBox->setChecked(true);
        ui->precisionSpinBox->setValue(displayParser.getValue("precision").toInt());

        //display mode
        QString m = displayParser.getValue("displayMode");
        if (m == QString("auto"))
            ui->notationComboBox->setCurrentIndex(0);
        else if (m == QString("decimal"))
            ui->notationComboBox->setCurrentIndex(1);
        else if (m == QString("scientific"))
            ui->notationComboBox->setCurrentIndex(2);
        else if (m == QString("currency"))
            ui->notationComboBox->setCurrentIndex(3);
        else if (m == QString("percentage"))
            ui->notationComboBox->setCurrentIndex(4);

        const QString sym = displayParser.getValue("currencySymbol");
        if (!sym.isEmpty())
            m_currencySymbolEdit->setText(sym);
    }

    //edit properties
    QString editProperties = meta->getFieldProperties(meta->EditProperty,
                                                      fieldId, collectionId);
    MetadataPropertiesParser editParser(editProperties);
    if (editParser.size()) {
        if (editParser.getValue("noEmpty") == "1")
            ui->requiredFieldCheckBox->setChecked(true);
        if (editParser.getValue("autoInc") == "1")
            m_autoIncCheckBox->setChecked(true);
        QString def = editParser.getValue("defaultValue");
        if (!def.isEmpty()) {
            def.replace("\\colon", ":").replace("\\semicolon", ";");
            m_defaultValueEdit->setText(def);
        }
    }
    updateNotationBox();
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void NumberFieldWizard::updateNotationBox()
{
    const int idx = ui->notationComboBox->currentIndex();
    bool enabled = idx != 0;
    ui->precisionGroupBox->setEnabled(enabled);
    const bool isCurrency = (idx == 3);
    m_currencyLabel->setVisible(isCurrency);
    m_currencySymbolEdit->setVisible(isCurrency);
    if (isCurrency && ui->precisionSpinBox->value() == 6)
        ui->precisionSpinBox->setValue(2);
}
