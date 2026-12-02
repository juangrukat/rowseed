#include "tablesummarybar.h"

#include "../components/databasemanager.h"
#include "../components/metadataengine.h"
#include "../utils/metadatapropertiesparser.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QSqlQuery>

TableSummaryBar::TableSummaryBar(QWidget *parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::NoFrame);
    setObjectName("tableSummaryBar");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 4, 10, 4);
    layout->setSpacing(12);

    m_countLabel = new QLabel(this);
    m_countLabel->setStyleSheet("font-weight: 600;");

    m_aggCombo = new QComboBox(this);
    m_aggCombo->addItem(tr("Sum"), "SUM");
    m_aggCombo->addItem(tr("Average"), "AVG");
    m_aggCombo->addItem(tr("Min"), "MIN");
    m_aggCombo->addItem(tr("Max"), "MAX");
    m_aggCombo->setFixedWidth(96);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    layout->addWidget(m_countLabel);
    layout->addWidget(m_aggCombo);
    layout->addWidget(m_summaryLabel, 1);

    connect(m_aggCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &TableSummaryBar::recompute);
}

void TableSummaryBar::refresh(int collectionId, const QString &sqlFilter)
{
    m_collectionId = collectionId;
    m_sqlFilter = sqlFilter;
    recompute();
}

void TableSummaryBar::recompute()
{
    if (m_collectionId <= 0) {
        m_countLabel->clear();
        m_summaryLabel->clear();
        m_aggCombo->setVisible(false);
        return;
    }

    auto &meta = MetadataEngine::getInstance();
    const QString table = meta.getTableName(m_collectionId);
    if (table.isEmpty())
        return;

    const QString where = m_sqlFilter.trimmed().isEmpty()
            ? QString()
            : QString(" WHERE (%1)").arg(m_sqlFilter);

    auto db = DatabaseManager::getInstance().getDatabase();
    QSqlQuery q(db);
    int totalRows = 0;
    if (q.exec(QString("SELECT COUNT(*) FROM \"%1\"%2").arg(table, where)) && q.next())
        totalRows = q.value(0).toInt();

    m_countLabel->setText(totalRows == 1 ? tr("1 record") : tr("%1 records").arg(totalRows));

    const QString fn = m_aggCombo->currentData().toString();
    const QString fnLabel = m_aggCombo->currentText();
    const int fieldCount = meta.getFieldCount(m_collectionId);
    QStringList parts;
    QLocale locale;

    for (int col = 1; col < fieldCount && parts.size() < 6; ++col) {
        const auto type = meta.getFieldType(col, m_collectionId);
        if (type != MetadataEngine::NumericType && type != MetadataEngine::ProgressType)
            continue;

        const QString colExpr = QString("CAST(\"%1\" AS REAL)").arg(col);
        const QString nonEmpty = QString("\"%1\" IS NOT NULL AND TRIM(CAST(\"%1\" AS TEXT)) != ''").arg(col);
        const QString clause = where.isEmpty()
                ? (" WHERE " + nonEmpty)
                : (where + " AND " + nonEmpty);

        if (!q.exec(QString("SELECT %1(%2) FROM \"%3\"%4").arg(fn, colExpr, table, clause))
                || !q.next() || q.isNull(0))
            continue;

        const double val = q.value(0).toDouble();
        const QString name = meta.getFieldName(col, m_collectionId);
        const QString disp = meta.getFieldProperties(MetadataEngine::DisplayProperty, col, m_collectionId);
        MetadataPropertiesParser parser(disp);

        QString formatted;
        if (type == MetadataEngine::ProgressType && parser.getValue("rating") == "1") {
            formatted = QString::number(val, 'f', fn == "AVG" ? 1 : 0) + QString::fromUtf8(" \xE2\x98\x85");
        } else if (parser.getValue("displayMode") == "currency") {
            QString sym = parser.getValue("currencySymbol");
            if (sym.isEmpty()) sym = "$";
            int prec = parser.getValue("precision").toInt();
            if (prec <= 0) prec = 2;
            formatted = (val < 0 ? "-" : "") + sym + locale.toString(qAbs(val), 'f', prec);
        } else if (parser.getValue("displayMode") == "percentage") {
            formatted = QString::number(val, 'f', 1) + "%";
        } else {
            formatted = locale.toString(val, 'f', (fn == "AVG" || val != qRound64(val)) ? 2 : 0);
        }
        parts.append(QString("%1 (%2): %3").arg(name, fnLabel, formatted));
    }

    m_aggCombo->setVisible(!parts.isEmpty());
    m_summaryLabel->setText(parts.join(QString::fromUtf8("  \xC2\xB7  ")));
}
