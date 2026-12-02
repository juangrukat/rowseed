/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "comboboxformwidget.h"
#include "../cascadepicker.h"
#include "../../utils/cascadechoices.h"
#include "../../utils/metadatapropertiesparser.h"
#include "../../utils/formwidgetvalidator.h"
#include "../../components/metadataengine.h"

#include <QtWidgets/QLabel>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>
#include <QtGui/QPainter>
#include <QtGui/QPixmap>
#include <QtCore/QVariant>

namespace {

QIcon choiceColorDot(int index)
{
    static const char *palette[] = {
        "#2563EB", "#16A34A", "#D97706", "#DC2626",
        "#7C3AED", "#0891B2", "#DB2777", "#4B5563"
    };
    QPixmap pix(12, 12);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(palette[index % 8]));
    p.drawEllipse(1, 1, 10, 10);
    return QIcon(pix);
}

} // namespace


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

ComboboxFormWidget::ComboboxFormWidget(QWidget *parent) :
    AbstractFormWidget(parent), m_default(-1),
    m_markEmpty(false)
{
    m_fieldNameLabel = new QLabel("Invalid Name", this);
    m_mainLayout = new QVBoxLayout(this);
    m_comboBox = new QComboBox(this);
    m_comboBox->setCurrentIndex(-1);

    m_mainLayout->addWidget(m_fieldNameLabel);
    m_mainLayout->addWidget(m_comboBox);
    m_mainLayout->addStretch();

    this->heightUnits = 1;
    this->widthUnits = 1;

    //connections
    connect(m_comboBox, SIGNAL(activated(int)),
            this, SLOT(validateData()));

    setupFocusPolicy();
}

void ComboboxFormWidget::setFieldName(const QString &name)
{
    m_fieldNameLabel->setText(name);
}

QString ComboboxFormWidget::getFieldName() const
{
    return m_fieldNameLabel->text();
}

void ComboboxFormWidget::clearData()
{
    if (m_cascade) {
        m_cascade->setValue({});
    } else if (m_multiSelect && m_tagsButton) {
        for (QAction *a : m_tagActions)
            a->setChecked(false);
        updateTagsButtonText();
    } else {
        m_comboBox->setCurrentIndex(-1);
    }
}

void ComboboxFormWidget::setData(const QVariant &data)
{
    if (m_cascade) {
        m_cascade->setValue(data.toString());
        return;
    }
    if (m_multiSelect && m_tagsButton) {
        const auto parts = data.toString().split(',', QString::SkipEmptyParts);
        QSet<int> selected;
        for (const QString &p : parts) {
            bool ok = false;
            int idx = p.trimmed().toInt(&ok);
            if (ok) selected.insert(idx);
        }
        for (int i = 0; i < m_tagActions.size(); ++i)
            m_tagActions.at(i)->setChecked(selected.contains(i));
        updateTagsButtonText();
        return;
    }
    int value;
    bool validData;

    value = data.toInt(&validData);
    if (validData) {
        m_comboBox->setCurrentIndex(value);
        m_lastValidIndex = value;
    } else {
        m_comboBox->setCurrentIndex(m_default);
    }

    //update style sheet according to display properties
    updateStyleSheet();
}

QVariant ComboboxFormWidget::getData() const
{
    if (m_cascade)
        return m_cascade->value();
    if (m_multiSelect && m_tagsButton) {
        QStringList indices;
        for (int i = 0; i < m_tagActions.size(); ++i) {
            if (m_tagActions.at(i)->isChecked())
                indices.append(QString::number(i));
        }
        return indices.join(',');
    }
    return m_comboBox->currentIndex();
}

void ComboboxFormWidget::loadMetadataDisplayProperties(const QString &metadata)
{
    if (CascadeChoices::enabled(metadata)) {
        if (!m_cascade) {
            m_cascade = new CascadePicker(this);
            m_mainLayout->insertWidget(1, m_cascade);
            m_comboBox->hide();
            setFocusProxy(m_cascade);
            connect(m_cascade, &CascadePicker::selectionEdited, this, &AbstractFormWidget::dataEdited);
        }
        m_cascade->setChoices(CascadeChoices::tree(metadata));
        return;
    }
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() == 0) return;

    m_multiSelect = parser.getValue("multiSelect") == "1";
    m_colorCoded = parser.getValue("colorCoded") == "1";

    QString v;

    //load items
    v = parser.getValue("items");
    m_itemNameList = v.split(',', QString::SkipEmptyParts);
    QStringList decodedItems;
    for (QString s : m_itemNameList) {
        s.replace("\\comma", ",");
        s.replace("\\colon", ":");
        s.replace("\\semicolon", ";");
        s.replace("\\doublequote", "\"");
        s.replace("\\singlequote", "'");
        decodedItems.append(s);
    }
    m_itemNameList = decodedItems;

    if (m_multiSelect) {
        if (!m_tagsButton) {
            m_tagsButton = new QToolButton(this);
            m_tagsButton->setPopupMode(QToolButton::InstantPopup);
            m_tagsButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
            m_tagsButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            m_tagsButton->setFocusPolicy(Qt::StrongFocus);
            m_mainLayout->insertWidget(1, m_tagsButton);
            m_comboBox->hide();
            setFocusProxy(m_tagsButton);
        }
        auto *menu = new QMenu(m_tagsButton);
        m_tagActions.clear();
        for (int i = 0; i < decodedItems.size(); ++i) {
            QAction *act = menu->addAction(decodedItems.at(i));
            act->setCheckable(true);
            if (m_colorCoded)
                act->setIcon(choiceColorDot(i));
            connect(act, &QAction::toggled, this, [this] {
                updateTagsButtonText();
                emit dataEdited();
            });
            m_tagActions.append(act);
        }
        m_tagsButton->setMenu(menu);
        updateTagsButtonText();
    } else {
        m_comboBox->clear();
        for (int i = 0; i < decodedItems.size(); ++i) {
            if (m_colorCoded)
                m_comboBox->addItem(choiceColorDot(i), decodedItems.at(i));
            else
                m_comboBox->addItem(decodedItems.at(i));
        }
    }

    v = parser.getValue("default");
    bool ok; int d;
    d = v.toInt(&ok);
    if (ok) m_default = d;

    v = parser.getValue("markEmpty");
    if (v == "1") m_markEmpty = true;
}

void ComboboxFormWidget::updateTagsButtonText()
{
    if (!m_tagsButton)
        return;
    QStringList chosen;
    for (int i = 0; i < m_tagActions.size(); ++i) {
        if (m_tagActions.at(i)->isChecked())
            chosen.append(m_itemNameList.value(i));
    }
    m_tagsButton->setText(chosen.isEmpty() ? tr("Select tags...") : chosen.join(", "));
}


//-----------------------------------------------------------------------------
// Protected slots
//-----------------------------------------------------------------------------

void ComboboxFormWidget::validateData()
{
    bool valid;

    QString editMetadata = MetadataEngine::getInstance().getFieldProperties(
                MetadataEngine::EditProperty, getFieldId());
    FormWidgetValidator validator(editMetadata, MetadataEngine::ComboboxType);
    QString errorMessage;

    valid = validator.validate(getData(), errorMessage);

    if (valid) {
        m_lastValidIndex = m_comboBox->currentIndex();
        emit dataEdited();
    } else {
        //restore last valid value
        m_comboBox->setCurrentIndex(m_lastValidIndex);

        //inform FormView that the widget needs attention
        //by animating the widget
        emit requiresAttention(errorMessage);
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void ComboboxFormWidget::updateStyleSheet()
{
    QString style;

    //generate style
    style.append(
                "QLabel {"
                "color: palette(mid); font-size: 11px; font-weight: 600;"
                );
    if (m_markEmpty && (m_comboBox->currentIndex() == -1)) {
        style.append(
                    "background-color: #FFDFDF;"
                    "border: 2px solid #FF7979;"
                    );
    }
    style.append("}");

    m_fieldNameLabel->setStyleSheet(style);
}

void ComboboxFormWidget::setupFocusPolicy()
{
    m_comboBox->setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(m_comboBox);
    setFocusPolicy(Qt::StrongFocus);
}
