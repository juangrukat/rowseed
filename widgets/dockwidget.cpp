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
