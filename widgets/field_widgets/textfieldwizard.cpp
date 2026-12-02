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

    if (auto *vbox = qobject_cast<QVBoxLayout *>(layout())) {
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_extraBox);
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_formulaBox);
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_linkBox);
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
    if (m_variant == "section") {
        ui->requiredFieldCheckBox->setChecked(false);
        ui->requiredFieldCheckBox->setVisible(false);
        m_extraBox->setVisible(false);
        m_formulaBox->setVisible(false);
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
    } else if (m_variant != "section") {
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
    for (const QString &variant : QStringList{"phone", "markdown", "location", "section", "calc", "link"}) {
        if (displayParser.getValue(variant) == "1") {
            setVariant(variant);
            break;
        }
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
