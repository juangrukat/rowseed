/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include <QStandardPaths>
#include "printdialog.h"
#include "ui_printdialog.h"

#include "../components/metadataengine.h"
#include "../components/databasemanager.h"
#include "../components/collectionpreferences.h"
#include "../models/standardmodel.h"
#include <QComboBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPageSize>
#include <QPrintPreviewDialog>
#include "../components/filemanager.h"
#include "../utils/metadatapropertiesparser.h"
#include "../utils/cascadechoices.h"
#include "../utils/definitionholder.h"

#include <QtSql/QSqlQuery>
#include <QtWidgets/QFileDialog>
#include <QtGui/QDesktopServices>
#include <QPrintDialog>
#include <QPrinter>
#include <QtGui/QTextDocument>
#include <QtCore/QDateTime>
#include <QtGui/QPixmapCache>
#include <cmath>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

PrintDialog::PrintDialog(const int collectionId,
                         const QList<int> &selectionRecordIdList,
                         const QList<int> &filteredRecordIdList,
                         QWidget *parent) :
    QDialog(parent),
    ui(new Ui::PrintDialog),
    m_selected(selectionRecordIdList),
    m_filtered(filteredRecordIdList),
    m_collectionId(collectionId),
    m_printCancelled(false)
{
    ui->setupUi(this);

    //setup ui text
    if (!selectionRecordIdList.isEmpty()) {
        ui->selectedRecordsRadio->setChecked(true);
        int count = selectionRecordIdList.size();
        //QString text = tr("%n file(s)", "", fileCount);
        //BUG workaround: investigate why it doesn't work (http://qt-project.org/doc/qt-4.8/i18n-source-translation.html#handling-plurals)
        QString itemText = (count == 1 )? tr("item") : tr("items");
        QString text = tr("Selected records (%1 %2)")
                .arg(QString::number(count))
                .arg(itemText);
        ui->selectedRecordsRadio->setText(text);
    }

    //components
    m_metadataEngine = &MetadataEngine::getInstance();
    setupReportEditor();

    //connections
    connect(ui->cancelButton, SIGNAL(clicked()),
            this, SLOT(reject()));
    connect(ui->pdfButton, SIGNAL(clicked()),
            this, SLOT(pdfButtonClicked()));
    connect(ui->printButton, SIGNAL(clicked()),
            this, SLOT(printButtonClicked()));
    connect(ui->cancelPrintButton, SIGNAL(clicked()),
            this, SLOT(cancelPrintButtonClicked()));
}

PrintDialog::~PrintDialog()
{
    delete ui;
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void PrintDialog::pdfButtonClicked()
{
    if (!hasFields())
        return;

    //get output file
    QString documentsDir = QStandardPaths::standardLocations(
                QStandardPaths::DocumentsLocation).at(0);
    QString fileName = QFileDialog::getSaveFileName(this,
                                                    tr("Save PDF file"),
                                                    documentsDir,
                                                    tr("PDF file(*.pdf)"));
    if (fileName.isEmpty()) {
        ui->stackedWidget->setCurrentIndex(0);
        return;
    }
    if (!fileName.endsWith(".pdf", Qt::CaseInsensitive))
        fileName.append(".pdf");

    ui->stackedWidget->setCurrentIndex(1);
    print(true, fileName);
}

void PrintDialog::printButtonClicked()
{
    ui->stackedWidget->setCurrentIndex(1);
    qApp->processEvents();

    print();
}

void PrintDialog::cancelPrintButtonClicked()
{
    m_printCancelled = true;
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void PrintDialog::setupReportEditor()
{
    setWindowTitle(tr("Report"));
    resize(560, 470);
    auto *options = new QWidget(ui->config);
    auto *form = new QFormLayout(options);
    m_title = new QLineEdit(m_metadataEngine->getCollectionName(m_collectionId), options);
    form->addRow(tr("Title"), m_title);

    m_fields = new QListWidget(options);
    m_fields->setDragDropMode(QAbstractItemView::InternalMove);
    m_fields->setMinimumHeight(110);
    m_fields->setAccessibleName(tr("Report fields. Check the fields to print and drag to reorder."));
    m_sort = new QComboBox(options);
    m_sort->addItem(tr("Record order"), 0);
    for (int column = 1; column < m_metadataEngine->getFieldCount(m_collectionId); ++column) {
        const auto name = m_metadataEngine->getFieldName(column, m_collectionId);
        auto *field = new QListWidgetItem(name, m_fields);
        field->setData(Qt::UserRole, column);
        field->setData(Qt::UserRole + 1, m_metadataEngine->stableFieldId(m_collectionId, column));
        field->setCheckState(Qt::Checked);
        m_sort->addItem(tr("%1 ascending").arg(name), column);
        m_sort->addItem(tr("%1 descending").arg(name), -column);
    }
    form->addRow(tr("Fields and order"), m_fields);
    form->addRow(tr("Sort by"), m_sort);

    m_page = new QComboBox(options);
    m_page->addItem(tr("A4"), int(QPageSize::A4));
    m_page->addItem(tr("Letter"), int(QPageSize::Letter));
    m_orientation = new QComboBox(options);
    m_orientation->addItem(tr("Portrait"), int(QPageLayout::Portrait));
    m_orientation->addItem(tr("Landscape"), int(QPageLayout::Landscape));
    m_pagination = new QComboBox(options);
    m_pagination->addItem(tr("Keep records together"), "keep_together");
    m_pagination->addItem(tr("One record per page"), "one_per_page");
    m_pagination->addItem(tr("Continuous (compact)"), "continuous");
    form->addRow(tr("Paper"), m_page);
    form->addRow(tr("Orientation"), m_orientation);
    form->addRow(tr("Pagination"), m_pagination);

    auto *templates = new QHBoxLayout;
    auto *load = new QPushButton(tr("Load template"), options);
    auto *save = new QPushButton(tr("Save template"), options);
    templates->addWidget(load);
    templates->addWidget(save);
    form->addRow(templates);
    connect(load, &QPushButton::clicked, this, &PrintDialog::loadTemplate);
    connect(save, &QPushButton::clicked, this, &PrintDialog::saveTemplate);
    ui->verticalLayout_3->insertWidget(1, options);

    m_filterOption = new QRadioButton(tr("Search results"), ui->groupBox);
    ui->verticalLayout_2->addWidget(m_filterOption);
    m_savedSearch = new QComboBox(ui->groupBox);
    m_savedSearch->addItem(tr("Current search (%1 records)").arg(m_filtered.size()), QString());
    for (const auto &name : CollectionPreferences::names(m_collectionId, "search"))
        m_savedSearch->addItem(name, name);
    ui->verticalLayout_2->addWidget(m_savedSearch);
    m_savedSearch->setEnabled(m_filterOption->isChecked());
    connect(m_filterOption, &QRadioButton::toggled, m_savedSearch, &QComboBox::setEnabled);
    ui->selectedRecordsRadio->setEnabled(!m_selected.isEmpty());

    auto *preview = new QPushButton(tr("Preview"), ui->config);
    ui->horizontalLayout->insertWidget(1, preview);
    connect(preview, &QPushButton::clicked, this, [this] {
        if (!hasFields())
            return;
        QPrinter printer;
        configurePage(printer);
        QTextDocument document;
        document.setHtml(renderReport(&printer));
        QPrintPreviewDialog dialog(&printer, this);
        connect(&dialog, &QPrintPreviewDialog::paintRequested, &document, [&document](QPrinter *device) {
            document.print(device);
        });
        dialog.exec();
    });
}

void PrintDialog::loadTemplate()
{
    const auto names = CollectionPreferences::names(m_collectionId, "reports");
    if (names.isEmpty()) {
        QMessageBox::information(this, tr("Report templates"), tr("This collection has no saved templates."));
        return;
    }
    const auto name = QInputDialog::getItem(this, tr("Report templates"), tr("Template"), names, 0, false);
    if (name.isEmpty())
        return;
    const auto saved = CollectionPreferences::load(m_collectionId, "reports", name);
    m_title->setText(saved.value("title").toString());
    for (int i = 0; i < m_fields->count(); ++i)
        m_fields->item(i)->setCheckState(Qt::Unchecked);
    int position = 0;
    for (const auto &field : saved.value("fields").toArray()) {
        for (int row = position; row < m_fields->count(); ++row) {
            if (m_fields->item(row)->data(Qt::UserRole + 1).toInt() == field.toInt()) {
                auto *item = m_fields->takeItem(row);
                item->setCheckState(Qt::Checked);
                m_fields->insertItem(position++, item);
                break;
            }
        }
    }
    const int stableSort = saved.value("sort").toInt();
    m_sort->setCurrentIndex(0);
    for (int i = 0; stableSort && i < m_fields->count(); ++i) {
        const auto *field = m_fields->item(i);
        if (field->data(Qt::UserRole + 1).toInt() == qAbs(stableSort)) {
            const int column = field->data(Qt::UserRole).toInt();
            m_sort->setCurrentIndex(qMax(0, m_sort->findData(stableSort > 0 ? column : -column)));
            break;
        }
    }
    m_page->setCurrentIndex(qMax(0, m_page->findData(saved.value("paper").toInt())));
    m_orientation->setCurrentIndex(qMax(0, m_orientation->findData(saved.value("orientation").toInt())));
    const int paginationIdx = m_pagination->findData(saved.value("pagination").toString());
    if (paginationIdx >= 0)
        m_pagination->setCurrentIndex(paginationIdx);
    const int search = m_savedSearch->findData(saved.value("search").toString());
    if (search > 0) {
        m_savedSearch->setCurrentIndex(search);
        m_filterOption->setChecked(true);
    }
}

void PrintDialog::saveTemplate()
{
    const auto name = QInputDialog::getText(this, tr("Save report template"), tr("Name")).trimmed();
    if (name.isEmpty())
        return;
    if (CollectionPreferences::names(m_collectionId, "reports").contains(name) &&
            QMessageBox::question(this, tr("Replace report template"),
                                  tr("Replace the saved template with these settings?")) != QMessageBox::Yes)
        return;
    QJsonArray fields;
    for (int i = 0; i < m_fields->count(); ++i) {
        const auto *field = m_fields->item(i);
        if (field->checkState() == Qt::Checked)
            fields.append(field->data(Qt::UserRole + 1).toInt());
    }
    const int sortColumn = m_sort->currentData().toInt();
    const int stableSort = sortColumn ? m_metadataEngine->stableFieldId(m_collectionId, qAbs(sortColumn)) : 0;
    const QJsonObject templateData{{"title", m_title->text()}, {"fields", fields},
        {"sort", sortColumn < 0 ? -stableSort : stableSort}, {"paper", m_page->currentData().toInt()},
        {"orientation", m_orientation->currentData().toInt()},
        {"pagination", m_pagination->currentData().toString()},
        {"search", m_filterOption->isChecked() ? m_savedSearch->currentData().toString() : QString()}};
    if (!CollectionPreferences::save(m_collectionId, "reports", name, templateData))
        QMessageBox::warning(this, tr("Report templates"), tr("Could not save the template."));
}

bool PrintDialog::hasFields() const
{
    for (int i = 0; i < m_fields->count(); ++i) {
        if (m_fields->item(i)->checkState() == Qt::Checked)
            return true;
    }
    QMessageBox::information(parentWidget(), tr("Report"), tr("Choose at least one field."));
    return false;
}

void PrintDialog::configurePage(QPrinter &printer) const
{
    printer.setPageSize(QPageSize(static_cast<QPageSize::PageSizeId>(m_page->currentData().toInt())));
    printer.setPageOrientation(static_cast<QPageLayout::Orientation>(m_orientation->currentData().toInt()));
}

void PrintDialog::print(bool pdf, QString pdfOutputPath)
{
    if (!hasFields()) {
        ui->stackedWidget->setCurrentIndex(0);
        return;
    }
    QPrinter printer;
    configurePage(printer);
    if (pdf) {
        printer.setOutputFileName(pdfOutputPath);
        printer.setOutputFormat(QPrinter::PdfFormat);
    } else {
        QPrintDialog printDialog(&printer, this);
        if (printDialog.exec() != QDialog::Accepted) {
            ui->stackedWidget->setCurrentIndex(0);
            return;
        }
    }
    const auto html = renderReport(&printer);
    if (m_printCancelled) {
        reject();
        return;
    }
    QTextDocument document(this);
    document.setHtml(html);
    document.print(&printer);
    accept();
}

QString PrintDialog::renderReport(const QPrinter *printer)
{
    m_printCancelled = false;
    const QString tableName = m_metadataEngine->getTableName(m_collectionId);
    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    const QString styleBlock =
            "<style type=\"text/css\">"
            "table { border-collapse: collapse; width: 100%; }"
            "table, th, td { border: 1px solid #D3D3D3; padding: 5px; font-size: 11pt;"
#ifdef Q_OS_WIN
            " font-family: Arial, \"Helvetica Neue\", Helvetica, sans-serif;"
#endif
            " }"
            "</style>";
    const QString headerHtml = QString("<h1>%1</h1><p>Generated by %2 on %3</p><br />")
            .arg(m_title->text().toHtmlEscaped(), DefinitionHolder::NAME,
                 QDateTime::currentDateTime().toString().toHtmlEscaped());
    QString htmlString = "<html><head>" + styleBlock + "</head><body>" + headerHtml;

    QString sql = QString("SELECT * FROM \"%1\"").arg(tableName);
    const bool scoped = !ui->allRecordsRadio->isChecked();
    const auto &records = m_filterOption->isChecked() ? m_filtered : m_selected;
    const QString savedSearch = m_filterOption->isChecked() ? m_savedSearch->currentData().toString() : QString();
    if (!savedSearch.isEmpty()) {
        const auto stored = CollectionPreferences::load(m_collectionId, "search", savedSearch);
        const QString filter = StandardModel::searchFilter(m_collectionId, stored.value("query").toString());
        sql += filter.isEmpty() ? " WHERE 0" : " WHERE (" + filter + ")";
    } else if (scoped) {
        QStringList ids;
        for (int id : records)
            ids.append(QString::number(id));
        sql += ids.isEmpty() ? " WHERE 0" : QString(" WHERE _id IN (%1)").arg(ids.join(','));
    }
    const int sort = m_sort->currentData().toInt();
    if (sort)
        sql += QString(" ORDER BY \"%1\" %2, _id").arg(qAbs(sort)).arg(sort > 0 ? "ASC" : "DESC");
    else
        sql += " ORDER BY _id";
    if (!query.exec(sql))
        return htmlString + tr("Could not load records.") + "</body></html>";
    ui->progressBar->setRange(0, scoped ? records.size() : 0);

    const QString paginationMode = m_pagination->currentData().toString();
    QSizeF pageSize;
    if (printer)
        pageSize = printer->pageRect(QPrinter::Point).size();
    auto measureHeight = [&](const QString &fragment) -> qreal {
        if (!pageSize.isValid() || pageSize.width() <= 0)
            return 0;
        QTextDocument probe;
        probe.setPageSize(pageSize);
        probe.setHtml("<html><head>" + styleBlock + "</head><body>" + fragment + "</body></html>");
        return probe.size().height();
    };
    const qreal pageHeight = pageSize.height();
    qreal usedHeight = (paginationMode == "keep_together") ? measureHeight(headerHtml) : 0;
    int recordIndex = 0;

    //generate text
    while (query.next()) {
        QString recordHtml = "<table>";

        for (int row = 0; row < m_fields->count(); ++row) {
            const auto *field = m_fields->item(row);
            if (field->checkState() != Qt::Checked)
                continue;
            const int i = field->data(Qt::UserRole).toInt();
            recordHtml.append("<tr>");
            recordHtml.append(QString("<td>%1:</td>")
                              .arg(m_metadataEngine->getFieldName(i, m_collectionId).toHtmlEscaped()));
            recordHtml.append("<td>");

            MetadataEngine::FieldType type = m_metadataEngine->getFieldType(i, m_collectionId);
            switch (type) {
            case MetadataEngine::TextType:
            case MetadataEngine::URLTextType:
            case MetadataEngine::EmailTextType:
                recordHtml.append(textTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::NumericType:
                recordHtml.append(numericTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::CreationDateType:
            case MetadataEngine::ModDateType:
            case MetadataEngine::DateType:
                recordHtml.append(dateTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::CheckboxType:
                recordHtml.append(checkboxTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::ComboboxType:
                recordHtml.append(comboboxTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::ProgressType:
                recordHtml.append(progressTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::ImageType:
                recordHtml.append(imageTypeItemHtml(query.value(i), i));
                break;
            case MetadataEngine::FilesType:
                recordHtml.append(filesTypeItemHtml(query.value(i), i));
                break;
            default:
                recordHtml.append(textTypeItemHtml(query.value(i), i));
                break;
            }

            recordHtml.append("</td>");
            recordHtml.append("</tr>");
        }

        recordHtml.append("</table><br /><hr />");

        if (paginationMode == "one_per_page") {
            if (recordIndex > 0)
                htmlString.append("<div style=\"page-break-before: always;\"></div>");
        } else if (paginationMode == "keep_together" && pageHeight > 0) {
            const qreal blockHeight = measureHeight(recordHtml);
            if (recordIndex > 0 && usedHeight > 0 && (usedHeight + blockHeight) > pageHeight) {
                htmlString.append("<div style=\"page-break-before: always;\"></div>");
                usedHeight = blockHeight;
            } else {
                usedHeight += blockHeight;
                if (usedHeight > pageHeight)
                    usedHeight = std::fmod(usedHeight, pageHeight);
            }
        }
        htmlString.append(recordHtml);
        ++recordIndex;

        ui->progressBar->setValue(ui->progressBar->value()+1);
        if (ui->stackedWidget->currentIndex() == 1)
            qApp->processEvents();
        if (m_printCancelled)
            return {};
    }

    //finalize html
    htmlString.append("</body></html>");

    return htmlString;
}

QString PrintDialog::textTypeItemHtml(const QVariant &data, int fieldId)
{
    const auto props = m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty, fieldId, m_collectionId);
    if (MetadataPropertiesParser(props).getValue("secret") == "1") return {};
    return data.toString().toHtmlEscaped().replace("\n", "<br />");
}

QString PrintDialog::numericTypeItemHtml(const QVariant &data, int fieldId)
{
    QString html;
    html.append("<span style=\"");

    QString dataString;
    bool empty = data.toString().isEmpty();

    //adapt to display properties
    QString metadata =
            m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty,
                                                 fieldId);
    MetadataPropertiesParser parser(metadata);
    QString v;

    v = parser.getValue("markNegative");
    if ((v == "1") && (data.toDouble() < 0.0)) {
        html.append("color:red;");
    }

    int precision;
    v = parser.getValue("precision");
    precision = v.toInt();

    v = parser.getValue("displayMode");
    if (v == "auto") {
        if (!empty)
            dataString = data.toString();
    } else if (v == "decimal") {
        if (!empty)
            dataString = QString::number(data.toDouble(), 'f', precision);
    } else if (v == "scientific") {
        if (!empty)
            dataString = QString::number(data.toDouble(), 'e', precision);
    } else {
        if (!empty)
            dataString = data.toString(); //if display mode not specified
    }

    //make use of the correct decimal point char
    QLocale locale;
    dataString.replace(".", locale.decimalPoint());

    html.append("\">");
    html.append(dataString.toHtmlEscaped());
    html.append("</span>");

    return html;
}

QString PrintDialog::dateTypeItemHtml(const QVariant &data, int fieldId)
{
    QLocale locale;
    QString dateFormat = locale.dateTimeFormat(QLocale::ShortFormat);

    //adapt to display properties
    QString metadata =
            m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty,
                                                 fieldId);
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() > 0) {
        QString v;

        v = parser.getValue("dateFormat");
        if (v == "1")
            dateFormat = locale.dateTimeFormat(QLocale::ShortFormat);
        else if (v == "2")
            dateFormat = locale.dateFormat(QLocale::ShortFormat);
        else if (v == "3")
            dateFormat = "ddd MMM d hh:mm yyyy";
        else if (v == "4")
            dateFormat = "ddd MMM d yyyy";
        else if (v == "5")
            dateFormat = "yyyy-MM-dd hh:mm";
        else if (v == "6")
            dateFormat = "yyyy-MM-dd";
    }

    return data.toDateTime().toString(dateFormat);
}

QString PrintDialog::checkboxTypeItemHtml(const QVariant &data, int fieldId)
{
    Q_UNUSED(fieldId);

    QString html;
    bool checked = data.toInt();

    if(checked)
        html.append(tr("Yes"));
    else
        html.append(tr("No"));

    return html;
}

QString PrintDialog::comboboxTypeItemHtml(const QVariant &data, int fieldId)
{
    bool ok;
    int itemId = data.toInt(&ok);
    if (!ok) itemId = -1;
    QString itemString;

    //adapt to display properties
    QString metadata =
            m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty,
                                                 fieldId);
    if (CascadeChoices::enabled(metadata))
        return CascadeChoices::paths(CascadeChoices::tree(metadata)).value(data.toString()).toHtmlEscaped();
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() > 0) {
        QString v;

        //load items from display properties
        QStringList items = parser.getValue("items")
                .split(',', Qt::SkipEmptyParts);

        //handle default
        v = parser.getValue("default");
        if ((!v.isEmpty()) && (itemId == -1)) {
            bool ok;
            itemId = v.toInt(&ok);
            if (!ok) itemId = -1;
        }

        if (itemId >= 0 && itemId < items.size())
            itemString = items.at(itemId);

        //replace some escape codes
        itemString.replace("\\comma", ",");
        itemString.replace("\\colon", ":");
        itemString.replace("\\semicolon", ";");
        itemString.replace("\\doublequote", "\"");
        itemString.replace("\\singlequote", "'");
    }

    return itemString.toHtmlEscaped();
}

QString PrintDialog::progressTypeItemHtml(const QVariant &data, int fieldId)
{
    QString html;

    int max = 100;
    int value = data.toInt();

    //display properties
    QString metadata =
            m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty,
                                                 fieldId);
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() > 0) {
        max = parser.getValue("max").toInt();
    }

    //calc percentage
    int percentage = (((double) value) / qMax(1, max)) * 100.0;
    html.append(QString::number(percentage) + "%");

    return html;
}

QString PrintDialog::imageTypeItemHtml(const QVariant &data, int fieldId)
{
    Q_UNUSED(fieldId);

    QString html;
    int fileId = data.toInt();
    if (fileId) {
        QString filePath;
        QString fileName;
        QString fileHash;
        QString origDirPath;
        QDateTime addedDateTime;
        FileManager fm;

        m_metadataEngine->getContentFile(fileId,
                                         fileName,
                                         fileHash,
                                         addedDateTime,
                                         origDirPath);

        filePath = fm.getFilesDirectory() + fileHash;

        //calc size
        QPixmap pixmap(filePath);
        QSize pixmapSize = pixmap.size();
        QSize newSize(256, 256);
        QRect imageRect = pixmap.scaled(QSize(256, 256),
                                        Qt::KeepAspectRatio,
                                        Qt::FastTransformation).rect();
        if ((newSize.width() > pixmapSize.width()) &&
                (newSize.height() > pixmapSize.height())) {
            newSize = pixmapSize;
        } else {
            newSize = QSize(imageRect.width(), imageRect.height());
        }

        html.append(QString("<img border=\"0\" src=\"%1\" width=\"%2\" height=\"%3\">")
                    .arg(QUrl::fromLocalFile(filePath).toString().toHtmlEscaped()).arg(newSize.width()).arg(newSize.height()));
    }

    return html;
}

QString PrintDialog::filesTypeItemHtml(const QVariant &data, int fieldId)
{
    auto ids = data.toString().split(',', Qt::SkipEmptyParts);
    MetadataPropertiesParser display(m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty,
                                                                           fieldId, m_collectionId));
    if (display.getValue("gallery") == "1") {
        QStringList images;
        for (const auto &id : ids)
            images.append(imageTypeItemHtml(id, fieldId));
        return images.join(" ");
    }
    const int fileCount = ids.size();
    //opt.text = tr("%n file(s)", "", fileCount);
    //BUG workaround: investigate why it doesn't work (http://qt-project.org/doc/qt-4.8/i18n-source-translation.html#handling-plurals)
    QString countString = (fileCount == 1 )? tr("%1 file").arg(fileCount) :
                                             tr("%1 files").arg(fileCount);

    return countString;
}
