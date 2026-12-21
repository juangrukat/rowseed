/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "textfieldwizard.h"
#include "ui_textfieldwizard.h"

#include "../../components/metadataengine.h"
#include "../../utils/metadatapropertiesparser.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

TextFieldWizard::TextFieldWizard(const QString &fieldName,
                                 QWidget *parent,
                                 AbstractFieldWizard::EditMode editMode) :
    AbstractFieldWizard(fieldName, parent, editMode),
    ui(new Ui::TextFieldWizard)
{
    ui->setupUi(this);

    m_extraBox = new QGroupBox(tr("Default Value"), this);
    auto *extraForm = new QFormLayout(m_extraBox);
    m_defaultValueEdit = new QLineEdit(m_extraBox);
    m_defaultValueEdit->setPlaceholderText(tr("Optional default (or prefix if auto-incrementing, e.g. ITEM-)"));
    m_autoIncCheckBox = new QCheckBox(tr("Auto-increment serial number on new records"), m_extraBox);
    extraForm->addRow(tr("Default / Prefix:"), m_defaultValueEdit);
    extraForm->addRow(m_autoIncCheckBox);

    m_formulaBox = new QGroupBox(tr("Calculation Formula"), this);
    auto *formulaForm = new QFormLayout(m_formulaBox);
    m_formulaEdit = new QLineEdit(m_formulaBox);
    m_formulaEdit->setPlaceholderText(tr("e.g. [Price] * [Quantity] or [First] + \" \" + [Last]"));
    formulaForm->addRow(tr("Formula:"), m_formulaEdit);
    m_formulaBox->setVisible(false);

    m_linkBox = new QGroupBox(tr("Link to Collection"), this);
    auto *linkForm = new QFormLayout(m_linkBox);
    m_linkCollectionCombo = new QComboBox(m_linkBox);
    m_linkDisplayCombo = new QComboBox(m_linkBox);
    auto &meta = MetadataEngine::getInstance();
    for (const QString &idStr : meta.getAllCollections()) {
        const int cid = idStr.toInt();
        if (cid > 0)
            m_linkCollectionCombo->addItem(meta.getCollectionName(cid), cid);
    }
    auto populateDisplayFields = [this] {
        m_linkDisplayCombo->clear();
        const int cid = m_linkCollectionCombo->currentData().toInt();
        if (cid <= 0) return;
        auto &m = MetadataEngine::getInstance();
        const int cnt = m.getFieldCount(cid);
        for (int col = 1; col < cnt; ++col)
            m_linkDisplayCombo->addItem(m.getFieldName(col, cid), col);
    };
    connect(m_linkCollectionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, populateDisplayFields);
    populateDisplayFields();
    linkForm->addRow(tr("Target collection:"), m_linkCollectionCombo);
    linkForm->addRow(tr("Display field:"), m_linkDisplayCombo);
    m_linkBox->setVisible(false);

    m_subtableBox = new QGroupBox(tr("Subtable Columns"), this);
    auto *subForm = new QFormLayout(m_subtableBox);
    m_subtableColsEdit = new QLineEdit("Item, Value", m_subtableBox);
    m_subtableColsEdit->setPlaceholderText(tr("Comma-separated column names, e.g. Item, Qty, Price"));
    subForm->addRow(tr("Columns:"), m_subtableColsEdit);
    m_subtableBox->setVisible(false);

    m_buttonBox = new QGroupBox(tr("Button Action"), this);
    auto *btnForm = new QFormLayout(m_buttonBox);
    m_buttonLabelEdit = new QLineEdit(fieldName, m_buttonBox);
    m_buttonActionCombo = new QComboBox(m_buttonBox);
    m_buttonActionCombo->addItem(tr("Copy record reference"), "copy_ref");
    m_buttonActionCombo->addItem(tr("Open first URL"), "open_url");
    m_buttonActionCombo->addItem(tr("Stamp today's date"), "stamp_date");
    m_buttonActionCombo->addItem(tr("Increment first number"), "increment");
    btnForm->addRow(tr("Label:"), m_buttonLabelEdit);
    btnForm->addRow(tr("Action:"), m_buttonActionCombo);
    m_buttonBox->setVisible(false);

    if (auto *vbox = qobject_cast<QVBoxLayout *>(layout())) {
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_extraBox);
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_formulaBox);
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_linkBox);
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_subtableBox);
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_buttonBox);
    }

    connect(ui->backButton, SIGNAL(clicked()),
            this, SIGNAL(backSignal()));
    connect(ui->finishButton, SIGNAL(clicked()),
            this, SIGNAL(finishSignal()));

    ui->finishButton->setFocus();
}

TextFieldWizard::~TextFieldWizard()
{
    delete ui;
}

void TextFieldWizard::setVariant(const QString &variant)
{
    m_variant = variant;
    m_subtableBox->setVisible(m_variant == "subtable");
    m_buttonBox->setVisible(m_variant == "button");
    if (m_variant == "section" || m_variant == "button" || m_variant == "uuid"
            || m_variant == "lookup" || m_variant == "rollup") {
        ui->requiredFieldCheckBox->setChecked(false);
        ui->requiredFieldCheckBox->setVisible(false);
        m_extraBox->setVisible(false);
        m_formulaBox->setVisible(false);
        m_linkBox->setVisible(false);
    } else if (m_variant == "calc") {
        ui->requiredFieldCheckBox->setChecked(false);
        ui->requiredFieldCheckBox->setVisible(false);
        m_extraBox->setVisible(false);
        m_formulaBox->setVisible(true);
        m_linkBox->setVisible(false);
    } else if (m_variant == "link") {
        m_extraBox->setVisible(false);
        m_formulaBox->setVisible(false);
        m_linkBox->setVisible(true);
    } else if (m_variant == "subtable") {
        m_extraBox->setVisible(false);
        m_formulaBox->setVisible(false);
        m_linkBox->setVisible(false);
    }
}

void TextFieldWizard::getFieldProperties(QString &displayProperties,
                                         QString &editProperties,
                                         QString &triggerProperties)
{
    if (!m_variant.isEmpty())
        displayProperties.append(m_variant + ":1;");

    if (m_variant == "calc") {
        QString formula = m_formulaEdit->text().trimmed();
        formula.replace(":", "\\colon").replace(";", "\\semicolon");
        if (!formula.isEmpty())
            displayProperties.append("formula:" + formula + ";");
    } else if (m_variant == "link") {
        const int targetColId = m_linkCollectionCombo->currentData().toInt();
        const int dispCol = qMax(1, m_linkDisplayCombo->currentData().toInt());
        displayProperties.append(QString("linkCollection:%1;linkDisplayCol:%2;").arg(targetColId).arg(dispCol));
        if (ui->requiredFieldCheckBox->isChecked()) {
            displayProperties.append("markEmpty:1;");
            editProperties.append("noEmpty:1;");
        }
    } else if (m_variant == "uuid") {
        editProperties.append("autoUuid:1;");
    } else if (m_variant == "button") {
        QString lbl = m_buttonLabelEdit->text().trimmed();
        if (lbl.isEmpty()) lbl = tr("Run");
        lbl.replace(":", "").replace(";", "");
        const QString act = m_buttonActionCombo->currentData().toString();
        displayProperties.append(QString("buttonLabel:%1;buttonAction:%2;").arg(lbl, act));
    } else if (m_variant == "subtable") {
        QStringList cols;
        for (QString c : m_subtableColsEdit->text().split(',', Qt::SkipEmptyParts)) {
            c = c.trimmed();
            if (!c.isEmpty())
                cols.append(c.replace(",", "\\comma").replace(":", "\\colon").replace(";", "\\semicolon"));
        }
        if (cols.isEmpty()) cols << "Item" << "Value";
        displayProperties.append("subtableCols:" + cols.join(',') + ";");
    } else if (m_variant != "section" && m_variant != "lookup" && m_variant != "rollup") {
        //create display properties metadata string
        if (ui->requiredFieldCheckBox->isChecked())
            displayProperties.append("markEmpty:1;");

        //create edit properties metadata string
        if (ui->requiredFieldCheckBox->isChecked())
            editProperties.append("noEmpty:1;");
        if (m_autoIncCheckBox->isChecked())
            editProperties.append("autoInc:1;");
        QString def = m_defaultValueEdit->text();
        if (!def.isEmpty()) {
            def.replace(":", "\\colon").replace(";", "\\semicolon");
            editProperties.append("defaultValue:" + def + ";");
        }
    }

    //create trigger properties metadata string
    //nothing for now
    Q_UNUSED(triggerProperties);
}

void TextFieldWizard::loadField(const int fieldId, const int collectionId)
{
    AbstractFieldWizard::loadField(fieldId, collectionId);

    MetadataEngine *meta = &MetadataEngine::getInstance();

    QString displayProperties = meta->getFieldProperties(meta->DisplayProperty,
                                                         fieldId, collectionId);
    MetadataPropertiesParser displayParser(displayProperties);
    for (const QString &variant : QStringList{"phone", "markdown", "location", "section", "calc", "link",
                                              "duration", "dateRange", "tags", "color", "barcode", "code",
                                              "secret", "uuid", "lookup", "rollup", "button", "subtable"}) {
        if (displayParser.getValue(variant) == "1") {
            setVariant(variant);
            break;
        }
    }
    if (m_variant == "button") {
        const QString lbl = displayParser.getValue("buttonLabel");
        if (!lbl.isEmpty()) m_buttonLabelEdit->setText(lbl);
        const int ai = m_buttonActionCombo->findData(displayParser.getValue("buttonAction"));
        if (ai >= 0) m_buttonActionCombo->setCurrentIndex(ai);
    } else if (m_variant == "subtable") {
        QString cols = displayParser.getValue("subtableCols");
        cols.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";");
        if (!cols.isEmpty()) m_subtableColsEdit->setText(cols);
    }
    if (m_variant == "calc") {
        QString formula = displayParser.getValue("formula");
        formula.replace("\\colon", ":").replace("\\semicolon", ";");
        m_formulaEdit->setText(formula);
    } else if (m_variant == "link") {
        const int cid = displayParser.getValue("linkCollection").toInt();
        const int dcol = displayParser.getValue("linkDisplayCol").toInt();
        const int ci = m_linkCollectionCombo->findData(cid);
        if (ci >= 0) m_linkCollectionCombo->setCurrentIndex(ci);
        const int di = m_linkDisplayCombo->findData(dcol);
        if (di >= 0) m_linkDisplayCombo->setCurrentIndex(di);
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
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------
