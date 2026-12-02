/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "numberformwidget.h"
#include "../../utils/platformcolorservice.h"
#include "../../utils/metadatapropertiesparser.h"
#include "../../utils/formwidgetvalidator.h"
#include "../../components/metadataengine.h"

#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QVBoxLayout>
#include <QtCore/QVariant>
#include <QtCore/QLocale>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

NumberFormWidget::NumberFormWidget(QWidget *parent) :
    AbstractFormWidget(parent), m_precision(6), m_markNegative(false),
    m_markEmpty(false), m_displayMode(AutoDetect), m_currencySymbol("$")
{
    m_fieldNameLabel = new QLabel("Invalid Name", this);
    m_mainLayout = new QVBoxLayout(this);
    m_lineEdit = new QLineEdit(this);

    //static styling
    m_fieldNameLabel->setStyleSheet("QLabel { color: palette(mid); font-size: 11px; font-weight: 600; }");

    //on mac disable focus rect around rounded borders
    m_lineEdit->setAttribute(Qt::WA_MacShowFocusRect, 0);

    m_mainLayout->addWidget(m_fieldNameLabel);
    m_mainLayout->addWidget(m_lineEdit);
    m_mainLayout->addStretch();

    this->heightUnits = 1;
    this->widthUnits = 1;

    //connections
    connect(m_lineEdit, SIGNAL(editingFinished()),
            this, SLOT(validateData()));

    setupFocusPolicy();
}

void NumberFormWidget::setFieldName(const QString &name)
{
    m_fieldNameLabel->setText(name);
}

QString NumberFormWidget::getFieldName() const
{
    return m_fieldNameLabel->text();
}

void NumberFormWidget::clearData()
{
    m_lineEdit->clear();
}

void NumberFormWidget::setData(const QVariant &data)
{
    QString value;
    QLocale locale;
    bool empty = data.toString().isEmpty();

    switch (m_displayMode) {
    case AutoDetect:
        if (!empty)
            value = data.toString();
        break;
    case DecimalNormal:
        if (!empty)
            value = QString::number(data.toDouble(), 'f', m_precision);
        break;
    case ScientificNotation:
        if (!empty)
            value = QString::number(data.toDouble(), 'e', m_precision);
        break;
    case Currency:
        if (!empty) {
            const double num = data.toDouble();
            value = (num < 0 ? "-" : "") + m_currencySymbol + locale.toString(qAbs(num), 'f', m_precision);
        }
        break;
    case Percentage:
        if (!empty)
            value = QString::number(data.toDouble(), 'f', m_precision) + "%";
        break;
    }

    //make use of the correct decimal point char
    if (m_displayMode != Currency)
        value.replace(".", locale.decimalPoint());

    m_lineEdit->setText(value);

    //update style sheet according to display properties
    updateStyleSheet();
}

QVariant NumberFormWidget::getData() const
{
    QString s = m_lineEdit->text().trimmed();
    if (!m_currencySymbol.isEmpty())
        s.remove(m_currencySymbol);
    s.remove('%').remove(' ');
    if (getFieldId() > 0 && FormWidgetValidator::isStrict(
            MetadataEngine::getInstance().getFieldProperties(MetadataEngine::EditProperty, getFieldId()))) {
        if (s.trimmed().isEmpty())
            return {};
        bool ok;
        const double number = QLocale().toDouble(s, &ok);
        return ok ? QVariant(number) : QVariant(s);
    }

    //determine which of '.' or ',' is decimal point
    QChar notDecimal;
    QLocale locale;
    if (locale.decimalPoint() == '.')
        notDecimal = ',';
    else
        notDecimal = '.';

    //remove all invalid characters ('e' and 'E' is for scientific notation)
    s.remove(QRegExp(QString("[A-DF-Za-df-z\\%1]").arg(notDecimal)));

    //toDouble handles automagically (LOL)
    //all conversions between the different formats
    bool ok;
    double d = locale.toDouble(s, &ok);
    if (ok)
        return d;
    else
        return ""; //empty value
}

bool NumberFormWidget::showHighlightSearchResults(const QString &searchString)
{
    bool r = m_lineEdit->text().contains(searchString, Qt::CaseInsensitive);
    QString highLightCSS = "QLabel {"
                           "background: yellow; }"
                           "QLineEdit { color: red; }";
    QString currentStyleSheet = this->styleSheet();
    if (r) {
        if (!currentStyleSheet.contains(highLightCSS))
            this->setStyleSheet(currentStyleSheet.append(highLightCSS));
    } else {
        this->setStyleSheet(currentStyleSheet.remove(highLightCSS));
    }

    return r;
}

void NumberFormWidget::loadMetadataDisplayProperties(const QString &metadata)
{   
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() == 0) return;

    QString v;

    v = parser.getValue("displayMode");
    if (v == "auto")
        m_displayMode = AutoDetect;
    else if (v == "decimal")
        m_displayMode = DecimalNormal;
    else if (v == "scientific")
        m_displayMode = ScientificNotation;
    else if (v == "currency")
        m_displayMode = Currency;
    else if (v == "percentage")
        m_displayMode = Percentage;

    const QString sym = parser.getValue("currencySymbol");
    if (!sym.isEmpty())
        m_currencySymbol = sym;

    v = parser.getValue("precision");
    bool ok; int p;
    p = v.toInt(&ok);
    if (ok) m_precision = p;

    v = parser.getValue("markNegative");
    if (v == "1") m_markNegative = true;

    v = parser.getValue("markEmpty");
    if (v == "1") m_markEmpty = true;
}


//-----------------------------------------------------------------------------
// Protected slots
//-----------------------------------------------------------------------------

void NumberFormWidget::validateData()
{
    bool valid;

    QString editMetadata = MetadataEngine::getInstance().getFieldProperties(
                MetadataEngine::EditProperty, getFieldId());
    FormWidgetValidator validator(editMetadata, MetadataEngine::NumericType);
    QString errorMessage;

    valid = validator.validate(this->getData(), errorMessage);

    if (valid) {
        emit dataEdited();
    } else {
        m_lineEdit->undo(); //restore last valid value

        //inform FormView that the widget needs attention
        //by animating the widget
        emit requiresAttention(errorMessage);
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void NumberFormWidget::updateStyleSheet()
{
    QColor c = PlatformColorService::getHighlightColor();
    QString style;

    //generate style
    style.append(
                "QLineEdit {"
                "border-radius: 6px;"
                "background-color: palette(base);"
                "color: palette(text);"
                "padding: 5px 8px;"
                );
    if (m_markNegative) {
        if (m_lineEdit->text().toDouble() < 0.0)
            style.append("color: #E5484D;");
    }
    if (m_markEmpty && m_lineEdit->text().isEmpty()) {
        style.append("border: 1.5px solid #E5484D;");
    } else {
        style.append("border: 1px solid palette(midlight);");
    }
    style.append("} QLineEdit:focus { border: 1.5px solid palette(highlight); }");

    m_lineEdit->setStyleSheet(style);
}

void NumberFormWidget::setupFocusPolicy()
{
    m_lineEdit->setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(m_lineEdit);
    setFocusPolicy(Qt::StrongFocus);
}
