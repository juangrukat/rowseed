#include "cascadepicker.h"
#include "../utils/cascadechoices.h"

#include <QAction>
#include <QJsonObject>
#include <QMenu>

CascadePicker::CascadePicker(QWidget *parent)
    : QToolButton(parent)
{
    setPopupMode(QToolButton::InstantPopup);
    setToolButtonStyle(Qt::ToolButtonTextOnly);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setFocusPolicy(Qt::StrongFocus);
    setText(tr("Choose a value"));
}

void CascadePicker::setChoices(const QJsonArray &choices)
{
    delete menu();
    m_paths = CascadeChoices::paths(choices);
    auto *items = new QMenu(this);
    items->addAction(tr("Clear selection"), this, [this] {
        setValue({});
        emit selectionEdited();
    });
    items->addSeparator();
    addChoices(items, choices);
    setMenu(items);
    setValue(m_id);
}

void CascadePicker::setValue(const QString &id)
{
    m_id = id;
    setText(m_paths.value(id, tr("Choose a value")));
}

void CascadePicker::addChoices(QMenu *menu, const QJsonArray &choices)
{
    for (const auto &entry : choices) {
        const auto node = entry.toObject();
        const auto label = node.value("label").toString();
        const auto id = node.value("id").toString();
        const auto children = node.value("children").toArray();
        if (children.isEmpty()) {
            menu->addAction(label, this, [this, id] {
                setValue(id);
                emit selectionEdited();
            });
        } else {
            addChoices(menu->addMenu(label), children);
        }
    }
}
