/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "viewtoolbarwidget.h"
#include "workspaceicons.h"
#include "searchlineedit.h"

#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QToolButton>
#include <QMenu>
#include <QtWidgets/QPushButton>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtWidgets/QButtonGroup>

//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

ViewToolBarWidget::ViewToolBarWidget(QWidget *parent) :
    QWidget(parent)
{
    //mainFrame
    m_mainFrame = new QFrame(this);
    m_mainFrame->setObjectName("recordToolbar");

    //tool buttons
    QKeySequence newKey(QKeySequence::New);
    m_newRecordButton = new QToolButton(m_mainFrame);
    m_newRecordButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_newRecordButton->setToolTip(tr("New Record (%1)")
                                  .arg(newKey.toString(QKeySequence::NativeText)));
    m_newRecordButton->setStatusTip(tr("Create a new empty record in the current collection"));
    m_newRecordButton->setText(tr("+ New record"));
    m_newRecordButton->setObjectName("newRecord");
    m_newRecordButton->setFocusPolicy(Qt::StrongFocus);

    QKeySequence duplicateKey(QString("CTRL+D"));
    m_duplicateRecordButton = new QToolButton(m_mainFrame);
    m_duplicateRecordButton->setText(tr("Duplicate Record"));
    m_duplicateRecordButton->setToolTip(tr("Duplicate Record (%1)")
                                        .arg(duplicateKey.toString(QKeySequence::NativeText)));
    m_duplicateRecordButton->setStatusTip(tr("Duplicate current record and add it to the same collection"));
    m_duplicateRecordButton->setIconSize(QSize(24, 24));
    m_duplicateRecordButton->setIcon(WorkspaceIcons::material("content_copy"));
    m_duplicateRecordButton->setObjectName("toolActionMid");
    m_duplicateRecordButton->setFocusPolicy(Qt::StrongFocus);
    m_duplicateRecordButton->setShortcut(duplicateKey);

#ifdef Q_OS_MACOS
    QKeySequence deleteKey(Qt::Key_Backspace);
#else
    QKeySequence deleteKey(QKeySequence::Delete);
#endif // Q_OS_MACOS
    m_deleteRecordButton = new QToolButton(m_mainFrame);
    m_deleteRecordButton->setText(tr("Delete Record"));
    m_deleteRecordButton->setToolTip(tr("Delete Record (%1)")
                                     .arg(deleteKey.toString(QKeySequence::NativeText)));
    m_deleteRecordButton->setStatusTip(tr("Removes permanently current record from the collection"));
    m_deleteRecordButton->setIconSize(QSize(24, 24));
    m_deleteRecordButton->setIcon(WorkspaceIcons::material("delete_outline"));
    m_deleteRecordButton->setObjectName("toolActionRight");
    m_deleteRecordButton->setFocusPolicy(Qt::StrongFocus);
    m_deleteRecordButton->setShortcut(deleteKey);

    m_fields = new QToolButton(m_mainFrame);
    m_fields->setText(tr("Fields ▾"));
    m_fields->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    m_fields->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(m_fields);
    m_fields->setMenu(menu);
    auto addFieldAction = [this, menu](const QString &label, const QString &icon,
                                       QKeySequence shortcut, void (ViewToolBarWidget::*signal)()) {
        auto *action = menu->addAction(WorkspaceIcons::material(icon), label);
        action->setShortcut(shortcut);
        addAction(action);
        connect(action, &QAction::triggered, this, signal);
    };
    addFieldAction(tr("New field…"), "add_box", Qt::CTRL | Qt::SHIFT | Qt::Key_N,
                   &ViewToolBarWidget::newFieldSignal);
    addFieldAction(tr("Duplicate field"), "library_add", Qt::CTRL | Qt::SHIFT | Qt::Key_D,
                   &ViewToolBarWidget::duplicateFieldSignal);
#ifdef Q_OS_MACOS
    const auto deleteFieldKey = Qt::CTRL | Qt::SHIFT | Qt::Key_Backspace;
#else
    const auto deleteFieldKey = Qt::CTRL | Qt::SHIFT | Qt::Key_Delete;
#endif
    addFieldAction(tr("Delete field…"), "remove_circle_outline", deleteFieldKey,
                   &ViewToolBarWidget::deleteFieldSignal);

    //formView
    m_formViewButton = new QPushButton(tr("Form"), m_mainFrame);
    m_formViewButton->setStatusTip(tr("Change current view mode to a form-like view"));
    m_formViewButton->setCheckable(true);
    m_formViewButton->setChecked(true);
    m_formViewButton->setFocusPolicy(Qt::StrongFocus);
    m_formViewButton->setObjectName("viewModeActionLeft");

    //tableView
    m_tableViewButton = new QPushButton(tr("Table"), m_mainFrame);
    m_tableViewButton->setStatusTip(tr("Change current view mode to a table-like view"));
    m_tableViewButton->setCheckable(true);
    m_tableViewButton->setFocusPolicy(Qt::StrongFocus);
    m_tableViewButton->setObjectName("viewModeActionMiddle");

    //cardView
    m_cardViewButton = new QPushButton(tr("Cards"), m_mainFrame);
    m_cardViewButton->setStatusTip(tr("Change current view mode to a visual card grid"));
    m_cardViewButton->setCheckable(true);
    m_cardViewButton->setFocusPolicy(Qt::StrongFocus);
    m_cardViewButton->setObjectName("viewModeActionRight");

    //button group
    m_viewModeButtonGroup = new QButtonGroup(m_mainFrame);
    m_viewModeButtonGroup->addButton(m_formViewButton);
    m_viewModeButtonGroup->addButton(m_tableViewButton);
    m_viewModeButtonGroup->addButton(m_cardViewButton);

    //previous record
    QKeySequence previous(Qt::CTRL | Qt::Key_Left);
    m_previousRecordButton = new QToolButton(m_mainFrame);
    m_previousRecordButton->setText(tr("Previous Record"));
    m_previousRecordButton->setToolTip(tr("Previous Record (%1)")
                                       .arg(previous.toString(QKeySequence::NativeText)));
    m_previousRecordButton->setStatusTip(tr("Navigate to the previous record"));
    m_previousRecordButton->setIconSize(QSize(24, 24));
    m_previousRecordButton->setIcon(WorkspaceIcons::material("chevron_left"));
    m_previousRecordButton->setObjectName("toolActionPrevRec");
    m_previousRecordButton->setFocusPolicy(Qt::StrongFocus);
    m_previousRecordButton->setShortcut(previous);

    //next record
    QKeySequence next(Qt::CTRL | Qt::Key_Right);
    m_nextRecordButton = new QToolButton(m_mainFrame);
    m_nextRecordButton->setText(tr("Next Record"));
    m_nextRecordButton->setToolTip(tr("Next Record (%1)")
                                   .arg(next.toString(QKeySequence::NativeText)));
    m_nextRecordButton->setStatusTip(tr("Navigate to the next record"));
    m_nextRecordButton->setIconSize(QSize(24, 24));
    m_nextRecordButton->setIcon(WorkspaceIcons::material("chevron_right"));
    m_nextRecordButton->setObjectName("toolActionNextRec");
    m_nextRecordButton->setFocusPolicy(Qt::StrongFocus);
    m_nextRecordButton->setShortcut(next);

    //search line
    m_searchLineEdit = new SearchLineEdit(m_mainFrame);
    m_searchLineEdit->setPlaceholderText(tr("Search records"));
    m_searchLineEdit->setMinimumWidth(128);
    m_searchLineEdit->setAccessibleName(tr("Search records"));
    m_searchLineEdit->setFocusPolicy(Qt::StrongFocus);

    //layout
    m_recordLayout = new QHBoxLayout;
    m_recordLayout->addWidget(m_newRecordButton);
    m_recordLayout->addWidget(m_duplicateRecordButton);
    m_recordLayout->addWidget(m_deleteRecordButton);
    m_recordLayout->setSpacing(2);

    m_viewModeLayout = new QHBoxLayout;
    m_viewModeLayout->addWidget(m_formViewButton);
    m_viewModeLayout->addWidget(m_tableViewButton);
    m_viewModeLayout->addWidget(m_cardViewButton);
    m_viewModeLayout->setSpacing(0);

    m_navLayout = new QHBoxLayout;
    m_navLayout->addWidget(m_previousRecordButton);
    m_navLayout->addWidget(m_nextRecordButton);
    m_navLayout->setSpacing(0);

    m_frameLayout = new QHBoxLayout(m_mainFrame);
    m_frameLayout->setContentsMargins(10, 5, 10, 5);
    m_frameLayout->setSpacing(8);
    m_frameLayout->addLayout(m_recordLayout);
    m_frameLayout->addWidget(m_fields);
    m_frameLayout->addStretch();
    m_frameLayout->addLayout(m_viewModeLayout);
    m_frameLayout->addStretch();
    m_frameLayout->addLayout(m_navLayout);
    m_frameLayout->addWidget(m_searchLineEdit, 2);
    m_filterPill = new QToolButton(m_mainFrame);
    m_filterPill->setToolTip(tr("Click to edit active multi-condition filter"));
    m_filterPill->setStyleSheet("QToolButton { background: palette(highlight); color: palette(highlighted-text); border-radius: 8px; padding: 4px 10px; font-weight: 600; }");
    m_filterPill->setVisible(false);
    connect(m_filterPill, &QToolButton::clicked, this, &ViewToolBarWidget::filterBuilderRequested);
    m_frameLayout->addWidget(m_filterPill);

    m_clearFilterPill = new QToolButton(m_mainFrame);
    m_clearFilterPill->setText(QString::fromUtf8("\xC3\x97")); // ×
    m_clearFilterPill->setToolTip(tr("Clear active filter"));
    m_clearFilterPill->setVisible(false);
    connect(m_clearFilterPill, &QToolButton::clicked, this, [this] {
        setSearchText(QString());
        setSearchLineFocus();
    });
    m_frameLayout->addWidget(m_clearFilterPill);

    m_filterButton = new QToolButton(m_mainFrame);
    m_filterButton->setText(tr("Filter"));
    m_filterButton->setToolTip(tr("Multi-condition filter builder (Smart Collection)"));
    m_frameLayout->addWidget(m_filterButton);
    connect(m_filterButton, &QToolButton::clicked, this, &ViewToolBarWidget::filterBuilderRequested);

    auto *savedSearches = new QToolButton(m_mainFrame);
    savedSearches->setText(tr("Saved"));
    savedSearches->setToolTip(tr("Saved views"));
    savedSearches->setAccessibleName(tr("Saved views"));
    m_frameLayout->addWidget(savedSearches);
    connect(savedSearches, &QToolButton::clicked, this, &ViewToolBarWidget::savedSearchesRequested);

    m_mainLayout = new QHBoxLayout(this);
    m_mainLayout->addWidget(m_mainFrame);
    m_mainLayout->setContentsMargins(0,0,0,0);

    // Keep the view switcher aligned with adjacent controls.
    m_formViewButton->setMinimumHeight(30);
    m_tableViewButton->setMinimumHeight(30);
    m_cardViewButton->setMinimumHeight(30);

    setLayout(m_mainLayout);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    createConnections();
}

QString ViewToolBarWidget::searchText() const
{
    return m_smartFilter.isEmpty() ? m_searchLineEdit->text() : m_smartFilter;
}

void ViewToolBarWidget::setSearchText(const QString &query)
{
    const bool changed = query != searchText();
    m_filterButton->setVisible(!query.startsWith("smart:"));
    if (query.startsWith("smart:")) {
        m_smartFilter = query;
        int ruleCount = 0;
        QString mode = "AND";
        const auto doc = QJsonDocument::fromJson(query.mid(6).toUtf8());
        if (doc.isObject()) {
            mode = doc.object().value("match").toString("AND");
            ruleCount = doc.object().value("rules").toArray().size();
        }
        m_filterPill->setText(ruleCount == 1
                              ? tr("Filter: 1 rule")
                              : tr("Filter: %1 rules (%2)").arg(ruleCount).arg(mode));
        m_filterPill->setVisible(true);
        m_clearFilterPill->setVisible(true);
        m_searchLineEdit->setVisible(false);
        if (changed)
            emit searchSignal(query);
        return;
    }
    m_smartFilter.clear();
    m_filterPill->setVisible(false);
    m_clearFilterPill->setVisible(false);
    m_searchLineEdit->setVisible(true);
    if (m_searchLineEdit->text() != query)
        m_searchLineEdit->setText(query); // textChanged emits searchSignal
    else if (changed)
        emit searchSignal(query);
}

void ViewToolBarWidget::setViewModeState(ViewMode m)
{
    switch(m) {
    case FormViewMode:
        m_formViewButton->setChecked(true);
        break;
    case TableViewMode:
        m_tableViewButton->setChecked(true);
        break;
    case CardViewMode:
        m_cardViewButton->setChecked(true);
        break;
    }
}

void ViewToolBarWidget::setSafeEditMode(const bool &safeMode)
{
    m_fields->setDisabled(safeMode);
    for (auto *action : m_fields->menu()->actions())
        action->setDisabled(safeMode);
}


//-----------------------------------------------------------------------------
// Public slots
//-----------------------------------------------------------------------------

void ViewToolBarWidget::setSearchLineFocus()
{
    if (!m_smartFilter.isEmpty()) {
        emit filterBuilderRequested();
        return;
    }
    m_searchLineEdit->setFocus();
    m_searchLineEdit->selectAll();
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void ViewToolBarWidget::SearchLineEditReturnPressed()
{
    emit searchSignal(m_searchLineEdit->text());
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void ViewToolBarWidget::createConnections()
{
    connect(m_formViewButton, SIGNAL(clicked()),
            this, SIGNAL(formViewModeSignal()));
    connect(m_tableViewButton, SIGNAL(clicked()),
            this, SIGNAL(tableViewModeSignal()));
    connect(m_cardViewButton, SIGNAL(clicked()),
            this, SIGNAL(cardViewModeSignal()));

    connect(m_nextRecordButton, SIGNAL(clicked()),
            this, SIGNAL(nextRecordSignal()));
    connect(m_previousRecordButton, SIGNAL(clicked()),
            this, SIGNAL(previousRecordSignal()));

    connect(m_newRecordButton, SIGNAL(clicked()),
            this, SIGNAL(newRecordSignal()));
    connect(m_duplicateRecordButton, SIGNAL(clicked()),
            this, SIGNAL(duplicateRecordSignal()));
    connect(m_deleteRecordButton, SIGNAL(clicked()),
            this, SIGNAL(deleteRecordSignal()));

    connect(m_searchLineEdit, SIGNAL(textChanged(QString)),
            this, SIGNAL(searchSignal(QString)));
    connect(m_searchLineEdit, SIGNAL(returnPressed()),
            this, SLOT(SearchLineEditReturnPressed()));
}
