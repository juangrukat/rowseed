#ifndef TEMPLATEDIALOG_H
#define TEMPLATEDIALOG_H

#include <QDialog>

class QLabel;
class QLineEdit;
class QListWidget;

class TemplateDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TemplateDialog(QWidget *parent = nullptr);
    int createdCollectionId() const { return m_createdId; }

private:
    void createSelectedTemplate();

    QListWidget *m_list;
    QLineEdit *m_nameEdit;
    QLabel *m_descLabel;
    int m_createdId = 0;
};

#endif // TEMPLATEDIALOG_H
