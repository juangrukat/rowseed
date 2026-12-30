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
#include <QtWidgets/QColorDialog>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QFrame>
#include <QtWidgets/QTableWidget>
#include <QtGui/QClipboard>
#include <QtGui/QColor>
#include <QtGui/QDesktopServices>
#include <QtGui/QFontDatabase>
#include <QtSql/QSqlQuery>
#include <QtCore/QDate>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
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
    m_colorSwatch = new QLabel(this);
    m_colorSwatch->setFixedSize(22, 22);
    m_colorSwatch->setVisible(false);
    m_linkCombo = new QComboBox(this);
    m_linkCombo->setVisible(false);
    m_actionButton = new QToolButton(this);
    m_previewButton = new QToolButton(this);
    m_textArea = new TextArea(this);
    m_markdownPreview = new QTextBrowser(this);
    m_sectionLine = new QFrame(this);
    m_subtableContainer = new QWidget(this);
    m_subtableContainer->setVisible(false);
    auto *subLayout = new QVBoxLayout(m_subtableContainer);
    subLayout->setContentsMargins(0, 0, 0, 0);
    subLayout->setSpacing(4);
    m_subtable = new QTableWidget(m_subtableContainer);
    m_subtable->horizontalHeader()->setStretchLastSection(true);
    m_subtable->verticalHeader()->setVisible(false);
    auto *subButtons = new QHBoxLayout;
    subButtons->setContentsMargins(0, 0, 0, 0);
    auto *addRowBtn = new QToolButton(m_subtableContainer);
    addRowBtn->setText(tr("+ Row"));
    auto *delRowBtn = new QToolButton(m_subtableContainer);
    delRowBtn->setText(tr("− Row"));
    subButtons->addWidget(addRowBtn);
    subButtons->addWidget(delRowBtn);
    subButtons->addStretch();
    subLayout->addWidget(m_subtable);
    subLayout->addLayout(subButtons);
    connect(addRowBtn, &QToolButton::clicked, this, [this] {
        m_updatingSubtable = true;
        m_subtable->insertRow(m_subtable->rowCount());
        m_updatingSubtable = false;
        validateData();
    });
    connect(delRowBtn, &QToolButton::clicked, this, [this] {
        const int row = m_subtable->currentRow();
        if (row >= 0) {
            m_updatingSubtable = true;
            m_subtable->removeRow(row);
            m_updatingSubtable = false;
            validateData();
        }
    });
    connect(m_subtable, &QTableWidget::itemChanged, this, [this] {
        if (!m_updatingSubtable)
            validateData();
    });

    //static styling
    m_fieldNameLabel->setForegroundRole(QPalette::Mid);
    m_fieldNameLabel->setStyleSheet("QLabel { font-size: 12px; font-weight: 600; }");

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
    m_lineLayout->addWidget(m_colorSwatch);
    m_lineLayout->addWidget(m_lineEdit);
    m_lineLayout->addWidget(m_linkCombo, 1);
    m_lineLayout->addWidget(m_actionButton);

    m_mainLayout->addLayout(m_headerLayout);
    m_mainLayout->addLayout(m_lineLayout);
    m_mainLayout->addWidget(m_textArea);
    m_mainLayout->addWidget(m_markdownPreview);
    m_mainLayout->addWidget(m_subtableContainer);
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
    if (m_variant == "subtable") {
        m_updatingSubtable = true;
        m_subtable->setRowCount(0);
        m_updatingSubtable = false;
    }
    if (m_variant == "color")
        updateColorSwatch();
}

void TextFormWidget::setData(const QVariant &data)
{
    if (m_variant == "section" || m_variant == "button")
        return;

    if (m_variant == "link") {
        populateLinkChoices();
        const int idx = m_linkCombo->findData(data.toString());
        m_linkCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        return;
    }

    if (m_variant == "subtable") {
        loadSubtable(data.toString());
        return;
    }

    if (m_multiLine) {
        m_textArea->setText(data.toString());
        if (m_variant == "markdown" && m_previewButton->isChecked())
            m_markdownPreview->document()->setMarkdown(data.toString());
    } else {
        m_lineEdit->setText(data.toString());
        if (m_variant == "color")
            updateColorSwatch();
    }

    //update style sheet according to display properties
    updateStyleSheet();
}

QVariant TextFormWidget::getData() const
{
    if (m_variant == "section" || m_variant == "button")
        return QString();
    if (m_variant == "link")
        return m_linkCombo->currentData().toString();
    if (m_variant == "subtable")
        return serializeSubtable();
    if (m_multiLine)
        return m_textArea->toPlainText();
    else
        return m_lineEdit->text();
}

bool TextFormWidget::showHighlightSearchResults(const QString &searchString)
{
    const bool r = !searchString.isEmpty() && getData().toString().contains(searchString, Qt::CaseInsensitive);
    m_fieldNameLabel->setForegroundRole(r ? QPalette::Link : QPalette::Mid);
    QList<QTextEdit::ExtraSelection> matches;
    if (r && m_multiLine) {
        QTextCursor cursor(m_textArea->document());
        while (!(cursor = m_textArea->document()->find(searchString, cursor)).isNull()) {
            QTextEdit::ExtraSelection match;
            match.cursor = cursor;
            match.format.setBackground(palette().highlight());
            match.format.setForeground(palette().highlightedText());
            matches.append(match);
        }
    }
    m_textArea->setExtraSelections(matches);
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
    for (const QString &variant : QStringList{"phone", "markdown", "location", "section", "calc", "link",
                                              "duration", "dateRange", "tags", "color", "barcode", "code",
                                              "secret", "uuid", "lookup", "rollup", "button", "subtable"}) {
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
    } else if (m_variant == "color") {
        m_colorSwatch->setVisible(true);
        m_lineEdit->setPlaceholderText(tr("#3B82F6 or comma-separated palette"));
        m_actionButton->setText(tr("Pick…"));
        m_actionButton->setToolTip(tr("Pick color"));
        m_actionButton->setVisible(true);
        updateColorSwatch();
    } else if (m_variant == "secret") {
        m_lineEdit->setEchoMode(QLineEdit::Password);
        m_previewButton->setText(tr("Show"));
        m_previewButton->setVisible(true);
        m_actionButton->setText(tr("Copy"));
        m_actionButton->setToolTip(tr("Copy secret value"));
        m_actionButton->setVisible(true);
    } else if (m_variant == "barcode" || m_variant == "uuid") {
        m_lineEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        if (m_variant == "uuid") {
            m_lineEdit->setReadOnly(true);
            m_lineEdit->setPlaceholderText(tr("(auto UUID)"));
        }
        m_actionButton->setText(tr("Copy"));
        m_actionButton->setVisible(true);
        updateFocusPolicy();
    } else if (m_variant == "duration") {
        m_lineEdit->setPlaceholderText(tr("e.g. 1h 30m or 01:30:00"));
    } else if (m_variant == "dateRange") {
        m_lineEdit->setPlaceholderText(tr("YYYY-MM-DD..YYYY-MM-DD"));
    } else if (m_variant == "tags") {
        m_lineEdit->setPlaceholderText(tr("tag1, tag2, tag3"));
    } else if (m_variant == "code") {
        m_textArea->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        if (!m_multiLine) {
            m_multiLine = true;
            m_textArea->setText(m_lineEdit->text());
            m_lineEdit->setVisible(false);
            m_textArea->setVisible(true);
        }
        updateFocusPolicy();
    } else if (m_variant == "lookup" || m_variant == "rollup") {
        m_lineEdit->setReadOnly(true);
        m_lineEdit->setPlaceholderText(m_variant == "lookup" ? tr("(lookup)") : tr("(rollup)"));
        updateFocusPolicy();
    } else if (m_variant == "button") {
        m_buttonAction = parser.getValue("buttonAction");
        m_buttonLabel = parser.getValue("buttonLabel");
        if (m_buttonLabel.isEmpty()) m_buttonLabel = getFieldName();
        m_lineEdit->setVisible(false);
        m_textArea->setVisible(false);
        m_actionButton->setText(m_buttonLabel);
        m_actionButton->setVisible(true);
        updateFocusPolicy();
    } else if (m_variant == "subtable") {
        m_subtableColumns.clear();
        for (QString col : parser.getValue("subtableCols").split(',', Qt::SkipEmptyParts)) {
            col.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";");
            m_subtableColumns.append(col.trimmed());
        }
        if (m_subtableColumns.isEmpty())
            m_subtableColumns << "Item" << "Value";
        m_subtable->setColumnCount(m_subtableColumns.size());
        m_subtable->setHorizontalHeaderLabels(m_subtableColumns);
        m_lineEdit->setVisible(false);
        m_textArea->setVisible(false);
        m_subtableContainer->setVisible(true);
        updateFocusPolicy();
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

    if (m_variant == "section" || m_variant == "link" || m_variant == "button" || m_variant == "subtable")
        return;

    const bool wantMultiLine = (heightUnits > 1) || (m_variant == "markdown") || (m_variant == "code");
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
    const bool hasLineAction = (m_variant == "phone" || m_variant == "location"
                                || m_variant == "color" || m_variant == "secret"
                                || m_variant == "barcode" || m_variant == "uuid");
    m_actionButton->setVisible(!m_multiLine && hasLineAction);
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
    if (m_variant == "color") {
        const QString first = getData().toString().section(',', 0, 0).trimmed();
        const QColor picked = QColorDialog::getColor(QColor::isValidColorName(first) ? QColor(first) : QColor("#3B82F6"), this);
        if (picked.isValid()) {
            m_lineEdit->setText(picked.name(QColor::HexRgb).toUpper());
            updateColorSwatch();
            validateData();
        }
        return;
    }
    if (m_variant == "secret" || m_variant == "barcode" || m_variant == "uuid") {
        const QString v = getData().toString();
        if (!v.isEmpty())
            QApplication::clipboard()->setText(v);
        return;
    }
    if (m_variant == "button") {
        if (m_buttonAction == "stamp_date")
            QApplication::clipboard()->setText(QDate::currentDate().toString(Qt::ISODate));
        else
            QApplication::clipboard()->setText(m_buttonLabel);
        return;
    }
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
#ifdef Q_OS_MACOS
        QDesktopServices::openUrl(QUrl("https://maps.apple.com/?q=" + encoded));
#else
        QDesktopServices::openUrl(QUrl("https://www.openstreetmap.org/search?query=" + encoded));
#endif
    }
}

void TextFormWidget::toggleMarkdownPreview(bool preview)
{
    if (m_variant == "secret") {
        m_lineEdit->setEchoMode(preview ? QLineEdit::Normal : QLineEdit::Password);
        m_previewButton->setText(preview ? tr("Hide") : tr("Show"));
        return;
    }
    if (m_variant != "markdown")
        return;
    if (preview)
        m_markdownPreview->document()->setMarkdown(m_textArea->toPlainText());
    m_textArea->setVisible(!preview);
    m_markdownPreview->setVisible(preview);
}

void TextFormWidget::updateColorSwatch()
{
    const QString first = m_lineEdit->text().section(',', 0, 0).trimmed();
    if (QColor::isValidColorName(first)) {
        m_colorSwatch->setStyleSheet(QString("background-color: %1; border: 1px solid palette(mid); border-radius: 4px;").arg(first));
    } else {
        m_colorSwatch->setStyleSheet("background-color: transparent; border: 1px dashed palette(mid); border-radius: 4px;");
    }
}

void TextFormWidget::loadSubtable(const QString &json)
{
    m_updatingSubtable = true;
    m_subtable->setRowCount(0);
    const auto doc = QJsonDocument::fromJson(json.toUtf8());
    if (doc.isArray()) {
        for (const auto &entry : doc.array()) {
            if (!entry.isObject()) continue;
            const auto obj = entry.toObject();
            const int r = m_subtable->rowCount();
            m_subtable->insertRow(r);
            for (int c = 0; c < m_subtableColumns.size(); ++c) {
                const QString val = obj.value(m_subtableColumns.at(c)).toVariant().toString();
                m_subtable->setItem(r, c, new QTableWidgetItem(val));
            }
        }
    }
    m_updatingSubtable = false;
}

QString TextFormWidget::serializeSubtable() const
{
    QJsonArray arr;
    for (int r = 0; r < m_subtable->rowCount(); ++r) {
        QJsonObject obj;
        bool any = false;
        for (int c = 0; c < m_subtableColumns.size(); ++c) {
            const auto *item = m_subtable->item(r, c);
            const QString val = item ? item->text() : QString();
            if (!val.isEmpty()) any = true;
            obj.insert(m_subtableColumns.at(c), val);
        }
        if (any)
            arr.append(obj);
    }
    return arr.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void TextFormWidget::populateLinkChoices()
{
    if (m_variant != "link" || m_linkCollectionId <= 0)
        return;
    const QString prev = m_linkCombo->currentData().toString();
    m_linkCombo->clear();
    m_linkCombo->addItem(tr("(None)"), QString());

    const QString table = MetadataEngine::getInstance().getTableName(m_linkCollectionId);
    if (table.isEmpty() || MetadataPropertiesParser(MetadataEngine::getInstance().getFieldProperties(
            MetadataEngine::DisplayProperty, m_linkDisplayCol, m_linkCollectionId)).getValue("secret") == "1")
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
