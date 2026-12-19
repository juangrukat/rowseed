#include "templatedialog.h"

#include "../components/collectiontemplates.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QMessageBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

TemplateDialog::TemplateDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("New Collection from Template"));
    resize(520, 380);

    auto *layout = new QVBoxLayout(this);
    m_list = new QListWidget(this);
    const auto templates = builtInTemplates();
    for (const auto &t : templates)
        m_list->addItem(t.name);

    m_descLabel = new QLabel(this);
    m_descLabel->setWordWrap(true);

    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(new QLabel(tr("Collection name:"), this));
    m_nameEdit = new QLineEdit(this);
    nameRow->addWidget(m_nameEdit);

    layout->addWidget(m_list, 1);
    layout->addWidget(m_descLabel);
    layout->addLayout(nameRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Create Collection"));
    connect(buttons, &QDialogButtonBox::accepted, this, &TemplateDialog::createSelectedTemplate);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        const auto list = builtInTemplates();
        if (row >= 0 && row < list.size()) {
            m_nameEdit->setText(list.at(row).name);
            m_descLabel->setText(list.at(row).description);
        }
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &TemplateDialog::createSelectedTemplate);

    m_list->setCurrentRow(0);
}

void TemplateDialog::createSelectedTemplate()
{
    const int row = m_list->currentRow();
    const auto list = builtInTemplates();
    if (row < 0 || row >= list.size())
        return;

    const auto &tpl = list.at(row);
    QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty())
        name = tpl.name;

    bool ok = false;
    m_createdId = createFromTemplate(tpl, name, ok);
    if (m_createdId > 0) {
        if (!ok)
            QMessageBox::warning(this, tr("Collection created"), tr("Some shortcuts could not be saved."));
        accept();
    } else {
        QMessageBox::warning(this, tr("New collection"), tr("Could not create this collection."));
    }
}
