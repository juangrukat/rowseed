/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "progressformwidget.h"
#include "../../utils/metadatapropertiesparser.h"
#include "../../utils/formwidgetvalidator.h"
#include "../../components/metadataengine.h"

#include <QtWidgets/QLabel>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QVBoxLayout>
#include <QtCore/QVariant>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

ProgressFormWidget::ProgressFormWidget(QWidget *parent) :
    AbstractFormWidget(parent),
    m_maxValue(100),
    m_lastValidProgress(0),
    m_rating(false)
{
    m_fieldNameLabel = new QLabel("Invalid Name", this);
    m_mainLayout = new QVBoxLayout(this);
    m_progressBar = new QProgressBar(this);
    m_spinBox = new QSpinBox(this);
    m_ratingContainer = new QWidget(this);
    m_ratingLayout = new QHBoxLayout(m_ratingContainer);
    m_ratingLayout->setContentsMargins(0, 0, 0, 0);
    m_ratingLayout->setSpacing(2);
    m_ratingContainer->setVisible(false);

    //static styling
    m_fieldNameLabel->setStyleSheet("QLabel { color: palette(mid); font-size: 11px; font-weight: 600; }");

    m_progressLayout = new QHBoxLayout;
    m_progressLayout->addWidget(m_spinBox);
    m_progressLayout->addWidget(m_progressBar);
    m_progressLayout->addWidget(m_ratingContainer);

    m_mainLayout->addWidget(m_fieldNameLabel);
    m_mainLayout->addLayout(m_progressLayout);
    m_mainLayout->addStretch();

    m_spinBox->setSizePolicy(QSizePolicy::Fixed,
                             QSizePolicy::Fixed);
    m_progressBar->setSizePolicy(QSizePolicy::MinimumExpanding,
                                 QSizePolicy::Fixed);

    this->heightUnits = 1;
    this->widthUnits = 2;

    //connections
    connect(m_spinBox, SIGNAL(editingFinished()),
            this, SLOT(validateData()));
    connect(m_spinBox, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int value) {
                m_progressBar->setValue(value);
                if (m_rating)
                    updateRatingStars(value);
            });

    setupFocusPolicy();
}

void ProgressFormWidget::setFieldName(const QString &name)
{
    m_fieldNameLabel->setText(name);
}

QString ProgressFormWidget::getFieldName() const
{
    return m_fieldNameLabel->text();
}

void ProgressFormWidget::clearData()
{
    m_spinBox->clear();
    m_spinBox->setValue(0);
    m_progressBar->setValue(0);
    m_lastValidProgress = 0;
    if (m_rating)
        updateRatingStars(0);
}

void ProgressFormWidget::setData(const QVariant &data)
{
    int value;
    bool validData;

    value = data.toInt(&validData);
    if (validData) {
        m_spinBox->setValue(value);
        m_progressBar->setValue(value);
        m_lastValidProgress = value;
        if (m_rating)
            updateRatingStars(value);
    } else {
        m_spinBox->setValue(0);
        m_progressBar->setValue(0);
        m_lastValidProgress = 0;
        if (m_rating)
            updateRatingStars(0);
    }
}

QVariant ProgressFormWidget::getData() const
{
   return m_spinBox->value();
}

void ProgressFormWidget::loadMetadataDisplayProperties(const QString &metadata)
{
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() == 0) return;

    m_rating = (parser.getValue("rating") == "1");
    int max = parser.getValue("max").toInt();
    if (max <= 0)
        max = m_rating ? 5 : 100;
    if (m_rating)
        max = qBound(1, max, 10);
    m_maxValue = max;

    m_spinBox->setButtonSymbols(QAbstractSpinBox::PlusMinus);
    m_spinBox->setRange(0, max);
    m_spinBox->setSuffix(tr(" of %1").arg(max));

    m_progressBar->setRange(0, max);
    m_progressBar->setVisible(!m_rating);
    m_ratingContainer->setVisible(m_rating);
    if (m_rating) {
        rebuildRatingStars();
        updateRatingStars(m_spinBox->value());
    }
}


//-----------------------------------------------------------------------------
// Protected
//-----------------------------------------------------------------------------

void ProgressFormWidget::focusOutEvent(QFocusEvent *event)
{
    validateData();

    QWidget::focusOutEvent(event);
}


//-----------------------------------------------------------------------------
// Protected slots
//-----------------------------------------------------------------------------

void ProgressFormWidget::validateData()
{
    bool valid;

    QString editMetadata = MetadataEngine::getInstance().getFieldProperties(
                MetadataEngine::EditProperty, getFieldId());
    FormWidgetValidator validator(editMetadata, MetadataEngine::ProgressType);
    QString errorMessage;

    valid = validator.validate(getData(), errorMessage);

    if (valid) {
        m_lastValidProgress = m_spinBox->value();
        emit dataEdited();
    } else {
        //restore last valid value
        m_spinBox->setValue(m_lastValidProgress);

        //inform FormView that the widget needs attention
        //by animating the widget
        emit requiresAttention(errorMessage);
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void ProgressFormWidget::setupFocusPolicy()
{
    m_spinBox->setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(m_spinBox);
    setFocusPolicy(Qt::StrongFocus);
}

void ProgressFormWidget::rebuildRatingStars()
{
    qDeleteAll(m_starButtons);
    m_starButtons.clear();
    while (QLayoutItem *item = m_ratingLayout->takeAt(0))
        delete item;

    for (int i = 1; i <= m_maxValue; ++i) {
        auto *star = new QToolButton(m_ratingContainer);
        star->setAutoRaise(true);
        star->setFocusPolicy(Qt::ClickFocus);
        star->setText(QString::fromUtf8("\xE2\x98\x86")); // ☆
        star->setStyleSheet("QToolButton { border: none; font-size: 18px; padding: 0 2px; }");
        connect(star, &QToolButton::clicked, this, [this, i] {
            const int next = (m_spinBox->value() == i) ? 0 : i;
            m_spinBox->setValue(next);
            validateData();
        });
        m_ratingLayout->addWidget(star);
        m_starButtons.append(star);
    }
    m_ratingLayout->addStretch();
}

void ProgressFormWidget::updateRatingStars(int value)
{
    for (int i = 0; i < m_starButtons.size(); ++i) {
        const bool filled = (i + 1) <= value;
        m_starButtons.at(i)->setText(filled ? QString::fromUtf8("\xE2\x98\x85")
                                            : QString::fromUtf8("\xE2\x98\x86"));
    }
}
