/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "emptyformwidget.h"
#include "../../widgets/workspaceicons.h"

#include <QAction>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

EmptyFormWidget::EmptyFormWidget(QWidget *parent) : QWidget(parent)
{
    setObjectName("emptyForm");
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addStretch();
    m_icon = new QLabel(this);
    m_title = new QLabel(this);
    m_title->setObjectName("emptyTitle");
    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);
    m_hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_icon, 0, Qt::AlignCenter);
    layout->addWidget(m_title, 0, Qt::AlignCenter);
    layout->addWidget(m_hint);
    layout->addSpacing(12);
    for (auto **button : {&m_template, &m_blank, &m_import, &m_field, &m_record}) {
        *button = new QToolButton(this);
        (*button)->setToolButtonStyle(Qt::ToolButtonTextOnly);
        (*button)->setFocusPolicy(Qt::StrongFocus);
        layout->addWidget(*button, 0, Qt::AlignCenter);
    }
    layout->addStretch();
    for (auto *button : {m_template, m_field, m_record})
        button->setObjectName("primaryAction");
    setState(AllMissing);
}

void EmptyFormWidget::setActions(QAction *fromTemplate, QAction *blank, QAction *importAction,
                                 QAction *field, QAction *record)
{
    m_template->setDefaultAction(fromTemplate);
    m_blank->setDefaultAction(blank);
    m_import->setDefaultAction(importAction);
    m_field->setDefaultAction(field);
    m_record->setDefaultAction(record);
    setState(m_state);
}

void EmptyFormWidget::setState(State state)
{
    m_state = state;
    const bool start = state == AllMissing || state == MissingModel;
    const bool field = state == FieldMissing;
    const auto icon = start ? "dashboard_customize" : field ? "add_box" : "note_add";
    m_icon->setPixmap(WorkspaceIcons::material(icon).pixmap(48, 48));
    m_title->setText(start ? tr("Welcome to Rowseed") :
                     field ? tr("Add your first field") : tr("Add your first record"));
    m_hint->setText(start ? tr("Start with a template, a blank collection or a CSV file.") :
                    field ? tr("Start with a field like Name or Title to identify each record.") :
                            tr("Your fields are ready for data."));
    m_template->setVisible(start);
    m_blank->setVisible(start);
    m_import->setVisible(start);
    m_record->setVisible(state == RecordMissing);
    m_field->setVisible(field);
}
