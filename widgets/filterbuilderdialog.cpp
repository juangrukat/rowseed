#include "filterbuilderdialog.h"

#include "../components/metadataengine.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

FilterBuilderDialog::FilterBuilderDialog(int collectionId, const QString &existingQuery, QWidget *parent)
    : QDialog(parent), m_collectionId(collectionId)
{
    setWindowTitle(tr("Filter Builder (Smart Collection)"));
    resize(560, 320);

    auto *mainLayout = new QVBoxLayout(this);

    auto *topRow = new QHBoxLayout;
    topRow->addWidget(new QLabel(tr("Match:"), this));
    m_matchMode = new QComboBox(this);
    m_matchMode->addItem(tr("All conditions (AND)"), "AND");
    m_matchMode->addItem(tr("Any condition (OR)"), "OR");
    topRow->addWidget(m_matchMode);
    topRow->addStretch();
    auto *addBtn = new QPushButton(tr("+ Add Condition"), this);
    connect(addBtn, &QPushButton::clicked, this, [this] { addRuleRow(); });
    topRow->addWidget(addBtn);
    mainLayout->addLayout(topRow);

    m_rulesLayout = new QVBoxLayout;
    mainLayout->addLayout(m_rulesLayout);
    mainLayout->addStretch();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, this, [this] {
        for (const auto &r : m_rows)
            r.container->deleteLater();
        m_rows.clear();
        accept();
    });
    mainLayout->addWidget(buttons);

    if (existingQuery.startsWith("smart:")) {
        const auto doc = QJsonDocument::fromJson(existingQuery.mid(6).toUtf8());
        if (doc.isObject()) {
            const auto obj = doc.object();
            if (obj.value("match").toString() == "OR")
                m_matchMode->setCurrentIndex(1);
            for (const auto &entry : obj.value("rules").toArray()) {
                const auto r = entry.toObject();
                addRuleRow(r.value("col").toInt(1), r.value("op").toString("contains"), r.value("val").toString());
            }
        }
    }
    if (m_rows.isEmpty())
        addRuleRow();
}

void FilterBuilderDialog::addRuleRow(int fieldCol, const QString &op, const QString &val)
{
    auto *rowWidget = new QWidget(this);
    auto *rowLayout = new QHBoxLayout(rowWidget);
    rowLayout->setContentsMargins(0, 2, 0, 2);

    auto *fieldCombo = new QComboBox(rowWidget);
    auto &meta = MetadataEngine::getInstance();
    const int count = meta.getFieldCount(m_collectionId);
    for (int col = 1; col < count; ++col)
        fieldCombo->addItem(meta.getFieldName(col, m_collectionId), col);
    const int fIdx = fieldCombo->findData(fieldCol);
    if (fIdx >= 0)
        fieldCombo->setCurrentIndex(fIdx);

    auto *opCombo = new QComboBox(rowWidget);
    opCombo->addItem(tr("contains"), "contains");
    opCombo->addItem(tr("does not contain"), "not_contains");
    opCombo->addItem(tr("equals"), "eq");
    opCombo->addItem(tr("does not equal"), "neq");
    opCombo->addItem(tr("greater than"), "gt");
    opCombo->addItem(tr("greater or equal"), "gte");
    opCombo->addItem(tr("less than"), "lt");
    opCombo->addItem(tr("less or equal"), "lte");
    opCombo->addItem(tr("is empty"), "empty");
    opCombo->addItem(tr("is not empty"), "not_empty");
    const int oIdx = opCombo->findData(op);
    if (oIdx >= 0)
        opCombo->setCurrentIndex(oIdx);

    auto *valueEdit = new QLineEdit(val, rowWidget);
    valueEdit->setPlaceholderText(tr("Value"));
    auto updateValEnabled = [opCombo, valueEdit] {
        const QString o = opCombo->currentData().toString();
        valueEdit->setEnabled(o != "empty" && o != "not_empty");
    };
    connect(opCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, updateValEnabled);
    updateValEnabled();

    auto *removeBtn = new QPushButton(tr("Remove"), rowWidget);
    connect(removeBtn, &QPushButton::clicked, this, [this, rowWidget] {
        for (int i = 0; i < m_rows.size(); ++i) {
            if (m_rows.at(i).container == rowWidget) {
                m_rows.removeAt(i);
                break;
            }
        }
        rowWidget->deleteLater();
    });

    rowLayout->addWidget(fieldCombo, 2);
    rowLayout->addWidget(opCombo, 2);
    rowLayout->addWidget(valueEdit, 3);
    rowLayout->addWidget(removeBtn);

    m_rulesLayout->addWidget(rowWidget);
    m_rows.append({rowWidget, fieldCombo, opCombo, valueEdit});
}

QString FilterBuilderDialog::filterQuery() const
{
    if (m_rows.isEmpty())
        return {};
    QJsonArray rules;
    for (const auto &r : m_rows) {
        const QString op = r.opCombo->currentData().toString();
        const QString val = r.valueEdit->text();
        if (op != "empty" && op != "not_empty" && val.isEmpty())
            continue;
        rules.append(QJsonObject{
            {"col", r.fieldCombo->currentData().toInt()},
            {"op", op},
            {"val", val}
        });
    }
    if (rules.isEmpty())
        return {};
    const QJsonObject payload{
        {"match", m_matchMode->currentData().toString()},
        {"rules", rules}
    };
    return "smart:" + QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
}
