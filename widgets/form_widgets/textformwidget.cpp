/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "textformwidget.h"
#include "../../widgets/textarea.h"
#include "../../utils/platformcolorservice.h"
#include "../../utils/metadatapropertiesparser.h"
#include "../../utils/formwidgetvalidator.h"
#include "../../components/metadataengine.h"
#include "../../components/databasemanager.h"
#include "../mainwindow.h"

#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QFrame>
#include <QtGui/QDesktopServices>
#include <QtSql/QSqlQuery>
#include <QtCore/QUrl>
#include <QtCore/QVariant>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

TextFormWidget::TextFormWidget(QWidget *parent) :
    AbstractFormWidget(parent), m_multiLine(false), m_markEmpty(false)
{
    m_fieldNameLabel = new QLabel("Invalid Name", this);
    m_mainLayout = new QVBoxLayout(this);
    m_headerLayout = new QHBoxLayout;
    m_lineLayout = new QHBoxLayout;
    m_lineEdit = new QLineEdit(this);
    m_linkCombo = new QComboBox(this);
    m_linkCombo->setVisible(false);
    m_actionButton = new QToolButton(this);
    m_previewButton = new QToolButton(this);
    m_textArea = new TextArea(this);
    m_markdownPreview = new QTextBrowser(this);
    m_sectionLine = new QFrame(this);

    //static styling
    m_fieldNameLabel->setStyleSheet("QLabel { color: palette(mid); font-size: 11px; font-weight: 600; }");

    //on mac disable focus rect around rounded borders
    m_lineEdit->setAttribute(Qt::WA_MacShowFocusRect, 0);
    m_textArea->setAttribute(Qt::WA_MacShowFocusRect, 0);

    m_actionButton->setFocusPolicy(Qt::ClickFocus);
    m_actionButton->setVisible(false);

    m_previewButton->setText(tr("Preview"));
    m_previewButton->setCheckable(true);
    m_previewButton->setFocusPolicy(Qt::ClickFocus);
    m_previewButton->setVisible(false);

    m_markdownPreview->setOpenExternalLinks(true);
    m_markdownPreview->setVisible(false);

    m_sectionLine->setFrameShape(QFrame::HLine);
    m_sectionLine->setFrameShadow(QFrame::Sunken);
    m_sectionLine->setVisible(false);

    m_headerLayout->setContentsMargins(0, 0, 0, 0);
    m_headerLayout->addWidget(m_fieldNameLabel);
    m_headerLayout->addStretch();
    m_headerLayout->addWidget(m_previewButton);

    m_lineLayout->setContentsMargins(0, 0, 0, 0);
    m_lineLayout->addWidget(m_lineEdit);
    m_lineLayout->addWidget(m_linkCombo, 1);
    m_lineLayout->addWidget(m_actionButton);

    m_mainLayout->addLayout(m_headerLayout);
    m_mainLayout->addLayout(m_lineLayout);
    m_mainLayout->addWidget(m_textArea);
    m_mainLayout->addWidget(m_markdownPreview);
    m_mainLayout->addWidget(m_sectionLine);
    m_mainLayout->addStretch();

    this->heightUnits = 1;
    this->widthUnits = 1;

    //since heightUnit = 1, make only line edit visible
    m_textArea->setVisible(false);

    //connections
    connect(m_lineEdit, SIGNAL(editingFinished()),
            this, SLOT(validateData()));
    connect(m_textArea, SIGNAL(editingFinished()),
            this, SLOT(validateData()));
    connect(m_actionButton, &QToolButton::clicked,
            this, &TextFormWidget::openActionLink);
    connect(m_previewButton, &QToolButton::toggled,
            this, &TextFormWidget::toggleMarkdownPreview);
    connect(m_linkCombo, QOverload<int>::of(&QComboBox::activated),
            this, &TextFormWidget::validateData);

    updateFocusPolicy();
}

void TextFormWidget::setFieldName(const QString &name)
{
    m_fieldNameLabel->setText(name);
}

QString TextFormWidget::getFieldName() const
{
    return m_fieldNameLabel->text();
}

void TextFormWidget::clearData()
{
    m_textArea->clear();
    m_lineEdit->clear();
    if (m_variant == "link" && m_linkCombo->count() > 0)
        m_linkCombo->setCurrentIndex(0);
}

void TextFormWidget::setData(const QVariant &data)
{
    if (m_variant == "section")
        return;

    if (m_variant == "link") {
        populateLinkChoices();
        const int idx = m_linkCombo->findData(data.toString());
        m_linkCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        return;
    }

    if (m_multiLine) {
        m_textArea->setText(data.toString());
        if (m_variant == "markdown" && m_previewButton->isChecked())
            m_markdownPreview->document()->setMarkdown(data.toString());
    } else {
        m_lineEdit->setText(data.toString());
    }

    //update style sheet according to display properties
    updateStyleSheet();
}

QVariant TextFormWidget::getData() const
{
    if (m_variant == "section")
        return QString();
    if (m_variant == "link")
        return m_linkCombo->currentData().toString();
    if (m_multiLine)
        return m_textArea->toPlainText();
    else
        return m_lineEdit->text();
}

bool TextFormWidget::showHighlightSearchResults(const QString &searchString)
{
    bool r = getData().toString().contains(searchString, Qt::CaseInsensitive);
    QString highLightCSS = "QLabel {"
                           "background: yellow; }"
                           "QLineEdit { color: red; }";
    QString currentStyleSheet = this->styleSheet();
    if (r) {
        if (!currentStyleSheet.contains(highLightCSS))
            this->setStyleSheet(currentStyleSheet.append(highLightCSS));

        static QTextCharFormat defaultFormat = m_textArea->currentCharFormat();
        m_textArea->setCurrentCharFormat(defaultFormat);

        QTextDocument *document = m_textArea->document();
        QTextCursor highlightCursor(document);
        QTextCursor cursor(document);

        cursor.beginEditBlock();

        QTextCharFormat plainFormat(highlightCursor.charFormat());
        QTextCharFormat colorFormat = plainFormat;
        colorFormat.setForeground(Qt::red);

        while (!highlightCursor.isNull() && !highlightCursor.atEnd()) {
            highlightCursor = document->find(searchString, highlightCursor);

            if (!highlightCursor.isNull()) {
                highlightCursor.movePosition(QTextCursor::WordRight,
                                             QTextCursor::KeepAnchor);
                highlightCursor.mergeCharFormat(colorFormat);
            }
        }

        cursor.endEditBlock();
    } else {
        this->setStyleSheet(currentStyleSheet.remove(highLightCSS));
    }

    return r;
}

void TextFormWidget::loadMetadataDisplayProperties(const QString &metadata)
{
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() == 0) return;

    QString v;

    v = parser.getValue("markEmpty");
    if (v == "1") m_markEmpty = true;

    m_variant.clear();
    for (const QString &variant : QStringList{"phone", "markdown", "location", "section", "calc", "link"}) {
        if (parser.getValue(variant) == "1") {
            m_variant = variant;
            break;
        }
    }

    if (m_variant == "phone") {
        m_actionButton->setText(tr("Call"));
        m_actionButton->setToolTip(tr("Call phone number"));
        m_actionButton->setVisible(true);
    } else if (m_variant == "location") {
        m_actionButton->setText(tr("Map"));
        m_actionButton->setToolTip(tr("Open location in Maps"));
        m_actionButton->setVisible(true);
    } else if (m_variant == "link") {
        m_linkCollectionId = parser.getValue("linkCollection").toInt();
        m_linkDisplayCol = qMax(1, parser.getValue("linkDisplayCol").toInt());
        m_lineEdit->setVisible(false);
        m_textArea->setVisible(false);
        m_linkCombo->setVisible(true);
        m_actionButton->setText(tr("Open"));
        m_actionButton->setToolTip(tr("Jump to linked collection"));
        m_actionButton->setVisible(true);
        populateLinkChoices();
        updateFocusPolicy();
    } else if (m_variant == "calc") {
        m_lineEdit->setReadOnly(true);
        m_lineEdit->setPlaceholderText(tr("(calculated)"));
        updateFocusPolicy();
    } else if (m_variant == "markdown") {
        m_previewButton->setVisible(true);
        if (!m_multiLine) {
            m_multiLine = true;
            m_textArea->setText(m_lineEdit->text());
            m_lineEdit->setVisible(false);
            m_textArea->setVisible(true);
        }
        updateFocusPolicy();
    } else if (m_variant == "section") {
        m_fieldNameLabel->setStyleSheet("QLabel { font-weight: 600; font-size: 14px; }");
        m_lineEdit->setVisible(false);
        m_textArea->setVisible(false);
        m_actionButton->setVisible(false);
        m_previewButton->setVisible(false);
        m_markdownPreview->setVisible(false);
        m_sectionLine->setVisible(true);
        updateFocusPolicy();
    }
}

void TextFormWidget::setHeightUnits(int heightUnits)
{
    AbstractFormWidget::setHeightUnits(heightUnits);

    if (m_variant == "section" || m_variant == "link")
        return;

    const bool wantMultiLine = (heightUnits > 1) || (m_variant == "markdown");
    if (wantMultiLine) {
        if (!m_multiLine) {
            m_multiLine = true;
            m_textArea->setText(m_lineEdit->text());
        }
    } else {
        if (m_multiLine) {
            m_multiLine = false;
            m_lineEdit->setText(m_textArea->toPlainText());
        }
    }

    m_lineEdit->setVisible(!m_multiLine);
    m_actionButton->setVisible(!m_multiLine && (m_variant == "phone" || m_variant == "location"));
    const bool showPreview = m_multiLine && m_variant == "markdown" && m_previewButton->isChecked();
    m_textArea->setVisible(m_multiLine && !showPreview);
    m_markdownPreview->setVisible(showPreview);
    updateFocusPolicy();
}


//-----------------------------------------------------------------------------
// Protected slots
//-----------------------------------------------------------------------------

void TextFormWidget::validateData()
{
    bool valid;

    QString editMetadata = MetadataEngine::getInstance().getFieldProperties(
                MetadataEngine::EditProperty, getFieldId());
    FormWidgetValidator validator(editMetadata, MetadataEngine::TextType);
    QString errorMessage;

    valid = validator.validate(getData(), errorMessage);

    if (valid) {
        emit dataEdited();
    } else {
        if (m_variant != "link") {
            if (m_multiLine)
                m_textArea->undo();
            else
                m_lineEdit->undo();
        }
        emit requiresAttention(errorMessage);
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void TextFormWidget::updateStyleSheet()
{
    QColor c = PlatformColorService::getHighlightColor();
    QString style;

    style.append(
                "QLineEdit {"
                "border-radius: 6px;"
                "background-color: palette(base);"
                "color: palette(text);"
                "padding: 5px 8px;"
                );
    if (m_markEmpty && getData().toString().isEmpty()) {
        style.append(
                    "border: 1.5px solid #E5484D;"
                    );
    } else {
        style.append("border: 1px solid palette(midlight);");
    }
    style.append(QString(
                     "}"
                     "QLineEdit:focus { "
                     "border: 1.5px solid palette(highlight);}"));

    m_lineEdit->setStyleSheet(style);
    m_textArea->setStyleSheet(style.replace("QLineEdit", "QTextEdit"));
}

void TextFormWidget::updateFocusPolicy()
{
    m_textArea->setTabChangesFocus(true);
    if (m_variant == "section" || m_variant == "calc") {
        m_lineEdit->setFocusPolicy(Qt::ClickFocus);
        m_textArea->setFocusPolicy(Qt::NoFocus);
        setFocusProxy(m_variant == "calc" ? m_lineEdit : nullptr);
        setFocusPolicy(m_variant == "calc" ? Qt::ClickFocus : Qt::NoFocus);
        return;
    }
    if (m_variant == "link") {
        m_linkCombo->setFocusPolicy(Qt::StrongFocus);
        m_lineEdit->setFocusPolicy(Qt::NoFocus);
        m_textArea->setFocusPolicy(Qt::NoFocus);
        setFocusProxy(m_linkCombo);
        setFocusPolicy(Qt::StrongFocus);
        return;
    }
    if (m_multiLine) {
        m_textArea->setFocusPolicy(Qt::StrongFocus);
        m_lineEdit->setFocusPolicy(Qt::NoFocus);
        setFocusProxy(m_textArea);
        setFocusPolicy(Qt::StrongFocus);
    } else {
        m_lineEdit->setFocusPolicy(Qt::StrongFocus);
        m_textArea->setFocusPolicy(Qt::NoFocus);
        setFocusProxy(m_lineEdit);
        setFocusPolicy(Qt::StrongFocus);
    }
}

void TextFormWidget::openActionLink()
{
    if (m_variant == "link" && m_linkCollectionId > 0) {
        for (QWidget *top : QApplication::topLevelWidgets()) {
            if (auto *mw = qobject_cast<MainWindow *>(top)) {
                mw->refreshWorkspace(m_linkCollectionId, false);
                break;
            }
        }
        return;
    }

    const QString value = getData().toString().trimmed();
    if (value.isEmpty())
        return;

    if (m_variant == "phone") {
        QString dial = value;
        dial.remove(' ').remove('(').remove(')').remove('-');
        QDesktopServices::openUrl(QUrl("tel:" + dial));
    } else if (m_variant == "location") {
        const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(value));
#ifdef Q_OS_MAC
        QDesktopServices::openUrl(QUrl("https://maps.apple.com/?q=" + encoded));
#else
        QDesktopServices::openUrl(QUrl("https://www.openstreetmap.org/search?query=" + encoded));
#endif
    }
}

void TextFormWidget::toggleMarkdownPreview(bool preview)
{
    if (m_variant != "markdown")
        return;
    if (preview)
        m_markdownPreview->document()->setMarkdown(m_textArea->toPlainText());
    m_textArea->setVisible(!preview);
    m_markdownPreview->setVisible(preview);
}

void TextFormWidget::populateLinkChoices()
{
    if (m_variant != "link" || m_linkCollectionId <= 0)
        return;
    const QString prev = m_linkCombo->currentData().toString();
    m_linkCombo->clear();
    m_linkCombo->addItem(tr("(None)"), QString());

    const QString table = MetadataEngine::getInstance().getTableName(m_linkCollectionId);
    if (table.isEmpty())
        return;
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    if (q.exec(QString("SELECT _id, \"%1\" FROM \"%2\" ORDER BY \"%1\"").arg(m_linkDisplayCol).arg(table))) {
        while (q.next()) {
            const QString id = q.value(0).toString();
            QString label = q.value(1).toString().simplified();
            if (label.isEmpty())
                label = tr("Record #%1").arg(id);
            m_linkCombo->addItem(label, id);
        }
    }
    const int idx = m_linkCombo->findData(prev);
    if (idx >= 0)
        m_linkCombo->setCurrentIndex(idx);
}
