/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "dockwidget.h"
#include "../views/collectionlistview/collectionlistview.h"

#include <QListWidget>
#include <QLabel>
#include <QTreeWidget>
#include <QToolButton>
#include <QInputDialog>
#include <QMessageBox>
#include "../components/collectionpreferences.h"
#include "../components/metadataengine.h"
#include <QtWidgets/QVBoxLayout>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

DockWidget::DockWidget(QWidget *parent) :
    QWidget(parent)
{
    //list view for collections
    m_collectionListView = new CollectionListView(this);

    //layout
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setSpacing(0);
    auto *folders = new QToolButton(this);
    folders->setText(tr("Folders"));
    folders->setObjectName("toggleFolders");
    folders->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    folders->setCheckable(true);
    folders->setArrowType(Qt::RightArrow);
    folders->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *tree = new QTreeWidget(this);
    tree->setObjectName("collectionFolders");
    tree->setHeaderHidden(true);
    tree->setIndentation(14);
    tree->hide();
    auto *move = new QToolButton(this);
    move->setText(tr("Move collection…"));
    move->hide();
    const auto refresh = [tree,folders] {
        if (!folders->isChecked()) return;
        tree->clear();
        auto &meta = MetadataEngine::getInstance();
        QMap<QString,QTreeWidgetItem *> groups;
        for (const auto &key : meta.getAllCollections()) {
            const int cid = key.toInt();
            auto *parent = tree->invisibleRootItem();
            QString full;
            const auto path = CollectionPreferences::load(cid,"sidebar","folder").value("path").toString();
            for (const auto &part : path.split('/',Qt::SkipEmptyParts)) {
                full += "/" + part;
                if (!groups.contains(full)) {
                    auto *group = new QTreeWidgetItem(parent,{part});
                    group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
                    groups.insert(full,group);
                }
                parent = groups.value(full);
            }
            auto *item = new QTreeWidgetItem(parent,{meta.getCollectionName(cid)});
            item->setData(0,Qt::UserRole,cid);
            if (cid == meta.getCurrentCollectionId()) tree->setCurrentItem(item);
        }
        tree->expandAll();
    };
    connect(m_collectionListView,&CollectionListView::collectionsChanged,tree,refresh);
    connect(folders,&QToolButton::toggled,this,[=](bool checked) {
        folders->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
        tree->setVisible(checked);
        move->setVisible(checked);
        refresh();
    });
    connect(tree,&QTreeWidget::itemSelectionChanged,this,[tree] {
        if (tree->selectedItems().isEmpty()) return;
        const int cid = tree->selectedItems().first()->data(0,Qt::UserRole).toInt();
        auto &meta = MetadataEngine::getInstance();
        if (cid && cid != meta.getCurrentCollectionId()) meta.setCurrentCollectionId(cid);
    });
    connect(&MetadataEngine::getInstance(),&MetadataEngine::currentCollectionIdChanged,tree,[tree](int cid) {
        for (QTreeWidgetItemIterator it(tree); *it; ++it)
            if ((*it)->data(0,Qt::UserRole).toInt() == cid && cid) {
                tree->setCurrentItem(*it);
                return;
            }
        tree->clearSelection();
    });
    connect(move,&QToolButton::clicked,this,[this,refresh] {
        const int current = MetadataEngine::getInstance().getCurrentCollectionId();
        if (!current) return;
        const auto old = CollectionPreferences::load(current,"sidebar","folder").value("path").toString();
        bool ok = false;
        const auto path = QInputDialog::getText(this,tr("Collection folder"),
            tr("Folder path, such as Creative / Photos. Leave empty to ungroup."),
            QLineEdit::Normal,old,&ok);
        if (!ok) return;
        QStringList parts;
        for (const auto &part : path.split('/'))
            if (!part.trimmed().isEmpty()) parts << part.trimmed();
        if (!CollectionPreferences::save(current,"sidebar","folder",{{"path",parts.join('/')}}))
            QMessageBox::warning(this,tr("Folders"),tr("Could not save this folder."));
        refresh();
    });
    m_mainLayout->addWidget(folders);
    m_mainLayout->addWidget(tree,3);
    m_mainLayout->addWidget(move);
    m_mainLayout->addWidget(m_collectionListView, 3);
    auto *heading = new QLabel(tr("Saved views"), this);
    heading->setObjectName("viewsHeading");
    m_mainLayout->addWidget(heading);
    m_views = new QListWidget(this);
    m_views->setObjectName("savedViews");
    m_views->setAccessibleName(tr("Saved views for this collection"));
    m_views->setIconSize(QSize(20, 20));
    m_views->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_mainLayout->addWidget(m_views, 2);
    m_mainLayout->setContentsMargins(0,0,0,0);
    setLayout(m_mainLayout);
    setMinimumWidth(150);
    setMaximumWidth(200);
}

void DockWidget::createNewCollection()
{
    m_collectionListView->createNewCollection();
}

void DockWidget::duplicateCollection()
{
    m_collectionListView->duplicateCollection();
}

void DockWidget::deleteCollection()
{
    m_collectionListView->deleteCollection();
}

CollectionListView *DockWidget::getCollectionListView()
{
    return m_collectionListView;
}
