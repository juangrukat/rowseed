/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "emptyformwidget.h"
#include "ui_emptyformwidget.h"
#include "../../widgets/mainwindow.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

EmptyFormWidget::EmptyFormWidget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::EmptyFormWidget)
{
    ui->setupUi(this);

    auto *actionsRow = new QHBoxLayout;
    actionsRow->addStretch();
    m_templateButton = new QPushButton(tr("Start from a Template"), this);
    m_templateButton->setDefault(true);
    m_importButton = new QPushButton(tr("Import CSV..."), this);
    m_newRecordButton = new QPushButton(tr("+ New Record"), this);
    m_newRecordButton->setDefault(true);
    actionsRow->addWidget(m_templateButton);
    actionsRow->addWidget(m_importButton);
    actionsRow->addWidget(m_newRecordButton);
    actionsRow->addStretch();

    if (auto *vbox = qobject_cast<QVBoxLayout *>(layout()))
        vbox->insertLayout(qMax(0, vbox->count() - 1), actionsRow);

    auto findMainWindow = []() -> MainWindow * {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (auto *mw = qobject_cast<MainWindow *>(w))
                return mw;
        }
        return nullptr;
    };
    connect(m_templateButton, &QPushButton::clicked, this, [findMainWindow] {
        if (auto *mw = findMainWindow())
            QMetaObject::invokeMethod(mw, "newCollectionFromTemplate", Qt::QueuedConnection);
    });
    connect(m_importButton, &QPushButton::clicked, this, [findMainWindow] {
        if (auto *mw = findMainWindow())
            QMetaObject::invokeMethod(mw, "importActionTriggered", Qt::QueuedConnection);
    });
    connect(m_newRecordButton, &QPushButton::clicked, this, [findMainWindow] {
        if (auto *mw = findMainWindow())
            QMetaObject::invokeMethod(mw, "newRecordActionTriggered", Qt::QueuedConnection);
    });
}

EmptyFormWidget::~EmptyFormWidget()
{
    delete ui;
}

void EmptyFormWidget::setState(State s)
{
    bool recordMissing, fieldMissing, collectionMissing, modelMissing;
    recordMissing = fieldMissing = collectionMissing = modelMissing = false;

    switch (s) {
    case AllMissing:
        collectionMissing = fieldMissing = recordMissing = true;
        break;
    case FieldMissing:
        fieldMissing = recordMissing = true;
        break;
    case RecordMissing:
        recordMissing = true;
        break;
    case MissingModel:
        modelMissing = true;
    }

    ui->noCollectionIcon->setVisible(collectionMissing);
    ui->noCollectionLabel->setVisible(collectionMissing);
    ui->noFieldIcon->setVisible(fieldMissing);
    ui->noFieldLabel->setVisible(fieldMissing);
    ui->noRecordIcon->setVisible(recordMissing);
    ui->noRecordLabel->setVisible(recordMissing);

    if (modelMissing)
        ui->label->hide();
    else
        ui->label->show();

    const bool showStarter = (s == AllMissing || s == MissingModel);
    m_templateButton->setVisible(showStarter);
    m_importButton->setVisible(showStarter);
    m_newRecordButton->setVisible(s == RecordMissing);
}
