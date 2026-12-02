#ifndef TABLESUMMARYBAR_H
#define TABLESUMMARYBAR_H

#include <QFrame>

class QComboBox;
class QLabel;

class TableSummaryBar : public QFrame
{
    Q_OBJECT

public:
    explicit TableSummaryBar(QWidget *parent = nullptr);
    void refresh(int collectionId, const QString &sqlFilter);

private:
    void recompute();

    int m_collectionId = 0;
    QString m_sqlFilter;
    QLabel *m_countLabel;
    QComboBox *m_aggCombo;
    QLabel *m_summaryLabel;
};

#endif // TABLESUMMARYBAR_H
