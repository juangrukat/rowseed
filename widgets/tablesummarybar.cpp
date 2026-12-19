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
    m_countLabel->setObjectName("recordCount");
    m_countLabel->setStyleSheet("font-weight: 600;");

    m_aggCombo = new QComboBox(this);
    m_aggCombo->addItem(tr("Sum"), "SUM");
    m_aggCombo->addItem(tr("Average"), "AVG");
    m_aggCombo->addItem(tr("Min"), "MIN");
    m_aggCombo->addItem(tr("Max"), "MAX");
    m_aggCombo->setFixedWidth(96);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setObjectName("aggregates");
    m_summaryLabel->setTextFormat(Qt::PlainText);
    m_summaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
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
    const QString fn = m_aggCombo->currentData().toString();
    const QString fnLabel = m_aggCombo->currentText();
    const int fieldCount = meta.getFieldCount(m_collectionId);

    // Count and aggregate in one scan. Only request more columns when some
    // of the first six are empty, preserving the six non-empty values limit.
    constexpr int limit = 6;
    QList<QPair<int, double>> values;
    int next = 1;
    do {
        QStringList expressions{"COUNT(*)"};
        QList<int> columns;
        while (next < fieldCount && columns.size() < limit) {
            const int col = next++;
            const auto type = meta.getFieldType(col, m_collectionId);
            if (type != MetadataEngine::NumericType && type != MetadataEngine::ProgressType)
                continue;
            columns.append(col);
            expressions.append(QString(R"(%1(CASE WHEN TRIM(CAST("%2" AS TEXT)) != '' THEN CAST("%2" AS REAL) END))")
                               .arg(fn).arg(col));
        }
        if (!q.exec(QString(R"(SELECT %1 FROM "%2"%3)").arg(expressions.join(","), table, where))
                || !q.next()) {
            m_countLabel->setText(tr("Summary unavailable"));
            m_summaryLabel->clear();
            m_aggCombo->hide();
            return;
        }
        const auto count = q.value(0).toLongLong();
        m_countLabel->setText(count == 1 ? tr("1 record") : tr("%1 records").arg(count));
        if (!count)
            break;
        for (int i = 0; i < columns.size() && values.size() < limit; ++i) {
            if (!q.isNull(i + 1))
                values.append(qMakePair(columns.at(i), q.value(i + 1).toDouble()));
        }
    } while (next < fieldCount && values.size() < limit);

    QStringList parts;
    QLocale locale;
    for (const auto &entry : values) {
        const int col = entry.first;
        const double val = entry.second;
        const auto type = meta.getFieldType(col, m_collectionId);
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
