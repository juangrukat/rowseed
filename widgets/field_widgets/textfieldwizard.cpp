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
            if (MetadataPropertiesParser(m.getFieldProperties(MetadataEngine::DisplayProperty, col, cid)).getValue("secret") != "1")
                m_linkDisplayCombo->addItem(m.getFieldName(col, cid), col);
    };
    connect(m_linkCollectionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, populateDisplayFields);
    populateDisplayFields();
    linkForm->addRow(tr("Target collection:"), m_linkCollectionCombo);
    linkForm->addRow(tr("Display field:"), m_linkDisplayCombo);
    m_linkBox->setVisible(false);

    m_relationBox = new QGroupBox(tr("Linked records"), this);
    auto *relation = new QFormLayout(m_relationBox);
    m_relationLink = new QComboBox;
    m_relationTarget = new QComboBox;
    m_operation = new QComboBox;
    m_operation->addItems({"count", "sum", "avg", "min", "max", "join"});
    relation->addRow(tr("Link"), m_relationLink);
    relation->addRow(tr("Field"), m_relationTarget);
    relation->addRow(m_operation);
    m_relationBox->hide();
    connect(m_relationLink, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        m_relationTarget->clear();
        const int cid = m_relationLink->currentData(Qt::UserRole+1).toInt();
        if (!cid) return;
        auto &m = MetadataEngine::getInstance();
        const int count = m.getFieldCount(cid);
        for (int i = 1; i < count; ++i) {
            const MetadataPropertiesParser props(m.getFieldProperties(MetadataEngine::DisplayProperty,i,cid));
            if (props.getValue("secret") != "1")
                m_relationTarget->addItem(m.getFieldName(i,cid),i);
        }
    });
    m_visibleWhen = new QComboBox;
    m_visibleWhen->addItem(tr("Always"), 0);
    const int current = meta.getCurrentCollectionId();
    const int count = current ? meta.getFieldCount(current) : 0;
    for (int i = 1; i < count; ++i) {
        if (MetadataPropertiesParser(meta.getFieldProperties(MetadataEngine::DisplayProperty,i,current)).getValue("secret") != "1")
            m_visibleWhen->addItem(meta.getFieldName(i,current), meta.stableFieldId(current,i));
    }
    m_visibleValue = new QLineEdit;
    m_visibleValue->setPlaceholderText(tr("Exact stored value"));
    extraForm->addRow(tr("Show when"), m_visibleWhen);
    extraForm->addRow(tr("Equals"), m_visibleValue);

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
        vbox->insertWidget(qMax(0, vbox->count() - 2), m_relationBox);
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
    const bool lookup = variant == "lookup";
    m_relationBox->setVisible(lookup || variant == "rollup");
    if (lookup || variant == "rollup") {
        m_operation->setVisible(!lookup);
        m_relationLink->clear();
        auto &m = MetadataEngine::getInstance();
        const int current = m.getCurrentCollectionId();
        for (const auto &id : m.getAllCollections()) {
            const int cid = id.toInt();
            if (lookup && cid != current) continue;
            const int count = m.getFieldCount(cid);
            for (int i = 1; i < count; ++i) {
                MetadataPropertiesParser props(m.getFieldProperties(MetadataEngine::DisplayProperty,i,cid));
                const int target = props.getValue("linkCollection").toInt();
                if (!target || (!lookup && target != current)) continue;
                m_relationLink->addItem(m.getCollectionName(cid) + " / " + m.getFieldName(i,cid),
                                        lookup ? m.stableFieldId(cid,i) : i);
                m_relationLink->setItemData(m_relationLink->count()-1, lookup ? target : cid, Qt::UserRole+1);
            }
        }
        m_relationLink->setCurrentIndex(-1);
        if (m_relationLink->count()) m_relationLink->setCurrentIndex(0);
        else m_relationLink->setPlaceholderText(tr("Create a link field first"));
        ui->finishButton->setEnabled(m_relationLink->count() && m_relationTarget->count());
    }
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

    if (m_visibleWhen->currentData().toInt() && !m_extraBox->isHidden()) {
        displayProperties += QString("visibleField:%1;visibleValue:%2;")
            .arg(m_visibleWhen->currentData().toInt())
            .arg(QString::fromLatin1(m_visibleValue->text().toUtf8().toHex()));
    }
    if (m_variant == "lookup") {
        displayProperties += QString("lookupLinkField:%1;lookupTargetCol:%2;")
            .arg(m_relationLink->currentData().toInt()).arg(m_relationTarget->currentData().toInt());
    } else if (m_variant == "rollup") {
        displayProperties += QString("rollupCollection:%1;rollupLinkCol:%2;rollupTargetCol:%3;rollupOp:%4;")
            .arg(m_relationLink->currentData(Qt::UserRole+1).toInt()).arg(m_relationLink->currentData().toInt())
            .arg(m_relationTarget->currentData().toInt()).arg(m_operation->currentText());
    } else if (m_variant == "calc") {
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
    m_visibleWhen->setCurrentIndex(qMax(0, m_visibleWhen->findData(displayParser.getValue("visibleField").toInt())));
    m_visibleValue->setText(QString::fromUtf8(QByteArray::fromHex(displayParser.getValue("visibleValue").toLatin1())));
    if (m_variant == "lookup" || m_variant == "rollup") {
        const bool lookup = m_variant == "lookup";
        const int link = displayParser.getValue(lookup ? "lookupLinkField" : "rollupLinkCol").toInt();
        for (int i = 0; i < m_relationLink->count(); ++i) {
            if (m_relationLink->itemData(i).toInt() == link &&
                    (lookup || m_relationLink->itemData(i, Qt::UserRole+1).toInt() == displayParser.getValue("rollupCollection").toInt()))
                m_relationLink->setCurrentIndex(i);
        }
        m_relationTarget->setCurrentIndex(m_relationTarget->findData(
            displayParser.getValue(lookup ? "lookupTargetCol" : "rollupTargetCol").toInt()));
        m_operation->setCurrentText(displayParser.getValue("rollupOp"));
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
