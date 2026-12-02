#include "cascadefieldwizard.h"
#include "../../utils/cascadechoices.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace {
QJsonArray serializeOptions(const QTreeWidgetItem *root)
{
    QJsonArray result;
    for (int i = 0; i < root->childCount(); ++i) {
        const auto *item = root->child(i);
        result.append(QJsonObject{{"id", item->data(0, Qt::UserRole).toString()},
                                  {"label", item->text(0)}, {"children", serializeOptions(item)}});
    }
    return result;
}

void loadOptions(QTreeWidgetItem *root, const QJsonArray &choices)
{
    for (const auto &entry : choices) {
        const auto node = entry.toObject();
        auto *item = new QTreeWidgetItem(root, {node.value("label").toString()});
        item->setData(0, Qt::UserRole, node.value("id").toString());
        loadOptions(item, node.value("children").toArray());
    }
}
}

CascadeFieldWizard::CascadeFieldWizard(const QString &name, QWidget *parent, EditMode mode)
    : AbstractFieldWizard(name, parent, mode)
{
    auto *layout = new QVBoxLayout(this);
    auto *help = new QLabel(tr("Add a choice, then select it to add choices at the next level."), this);
    help->setWordWrap(true);
    layout->addWidget(help);
    m_options = new QTreeWidget(this);
    m_options->setHeaderLabel(tr("Choices"));
    layout->addWidget(m_options);

    auto *tools = new QHBoxLayout;
    auto *root = new QPushButton(tr("Add choice"), this);
    auto *child = new QPushButton(tr("Add child"), this);
    auto *rename = new QPushButton(tr("Rename"), this);
    auto *remove = new QPushButton(tr("Remove"), this);
    for (auto *button : {root, child, rename, remove})
        tools->addWidget(button);
    layout->addLayout(tools);
    connect(root, &QPushButton::clicked, this, [this] { addOption(m_options->invisibleRootItem()); });
    connect(child, &QPushButton::clicked, this, [this] { addOption(m_options->currentItem()); });
    connect(rename, &QPushButton::clicked, this, [this] {
        if (auto *item = m_options->currentItem()) {
            bool accepted;
            const auto label = QInputDialog::getText(this, tr("Rename choice"), tr("Label"),
                                                     QLineEdit::Normal, item->text(0), &accepted).trimmed();
            if (accepted && !label.isEmpty())
                item->setText(0, label);
        }
    });
    connect(remove, &QPushButton::clicked, this, [this] { delete m_options->currentItem(); });

    auto *buttons = new QHBoxLayout;
    auto *back = new QPushButton(tr("Back"), this);
    auto *finish = new QPushButton(tr("Finish"), this);
    buttons->addWidget(back);
    buttons->addStretch();
    buttons->addWidget(finish);
    layout->addLayout(buttons);
    connect(back, &QPushButton::clicked, this, &AbstractFieldWizard::backSignal);
    connect(finish, &QPushButton::clicked, this, [this] {
        if (m_options->topLevelItemCount())
            emit finishSignal();
        else
            addOption(m_options->invisibleRootItem());
    });
}

void CascadeFieldWizard::addOption(QTreeWidgetItem *parent)
{
    if (!parent)
        return;
    const auto label = QInputDialog::getText(this, tr("New choice"), tr("Label")).trimmed();
    if (label.isEmpty())
        return;
    auto *item = new QTreeWidgetItem(parent, {label});
    item->setData(0, Qt::UserRole, "c" + QUuid::createUuid().toString(QUuid::Id128));
    m_options->expandItem(parent);
    m_options->setCurrentItem(item);
}

void CascadeFieldWizard::getFieldProperties(QString &display, QString &, QString &)
{
    display = CascadeChoices::encode(serializeOptions(m_options->invisibleRootItem()));
}

void CascadeFieldWizard::loadField(int fieldId, int collectionId)
{
    AbstractFieldWizard::loadField(fieldId, collectionId);
    const auto display = MetadataEngine::getInstance().getFieldProperties(MetadataEngine::DisplayProperty,
                                                                          fieldId, collectionId);
    loadOptions(m_options->invisibleRootItem(), CascadeChoices::tree(display));
    m_options->expandAll();
}
