#ifndef FILTERBUILDERDIALOG_H
#define FILTERBUILDERDIALOG_H

#include <QDialog>
#include <QVector>

class QComboBox;
class QLineEdit;
class QVBoxLayout;

class FilterBuilderDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FilterBuilderDialog(int collectionId, const QString &existingQuery = QString(),
                                 QWidget *parent = nullptr);
    QString filterQuery() const;

private:
    struct RuleRow {
        QWidget *container;
        QComboBox *fieldCombo;
        QComboBox *opCombo;
        QLineEdit *valueEdit;
    };

    void addRuleRow(int fieldCol = 1, const QString &op = "contains", const QString &val = QString());

    int m_collectionId;
    QComboBox *m_matchMode;
    QVBoxLayout *m_rulesLayout;
    QVector<RuleRow> m_rows;
};

#endif // FILTERBUILDERDIALOG_H
