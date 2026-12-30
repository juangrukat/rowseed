/**
  * \class PrintDialog
  * \brief This dialog is used to print or save to PDF records.
  * \author Giorgio Wicklein - GIOWISYS Software
  * \date 12/11/2012
  */

#ifndef PRINTDIALOG_H
#define PRINTDIALOG_H


//-----------------------------------------------------------------------------
// Headers
//-----------------------------------------------------------------------------

#include <QtWidgets/QDialog>


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------

namespace Ui {
class PrintDialog;
}

class MetadataEngine;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPrinter;
class QRadioButton;


//-----------------------------------------------------------------------------
// PrintDialog
//-----------------------------------------------------------------------------

class PrintDialog : public QDialog
{
    Q_OBJECT
    
public:
    /**
     * @brief Constructor
     * @param collectionId - the collection to print
     * @param selectionRecordIdList - list of record ids to print (if print selection)
     * @param parent - parent widget
     */
    explicit PrintDialog(const int collectionId,
                         const QList<int> &selectionRecordIdList,
                         const QList<int> &filteredRecordIdList,
                         QWidget *parent = nullptr);
    ~PrintDialog();

private slots:
    void pdfButtonClicked();
    void printButtonClicked();
    void cancelPrintButtonClicked();
    
private:
    void setupReportEditor();
    void loadTemplate();
    void saveTemplate();
    void configurePage(QPrinter &printer) const;
    friend class GuiSmokeTest;
    QString renderReport(const QPrinter *printer = nullptr);
    bool hasFields() const;
    void print(bool pdf = false, QString pdfOutputPath = QString());
    QString textTypeItemHtml(const QVariant &data, int fieldId);
    QString numericTypeItemHtml(const QVariant &data, int fieldId);
    QString dateTypeItemHtml(const QVariant &data, int fieldId);
    QString checkboxTypeItemHtml(const QVariant &data, int fieldId);
    QString comboboxTypeItemHtml(const QVariant &data, int fieldId);
    QString progressTypeItemHtml(const QVariant &data, int fieldId);
    QString imageTypeItemHtml(const QVariant &data, int fieldId);
    QString filesTypeItemHtml(const QVariant &data, int fieldId);

    Ui::PrintDialog *ui;
    const QList<int> m_selected;
    const QList<int> m_filtered;
    QLineEdit *m_title;
    QListWidget *m_fields;
    QComboBox *m_sort;
    QComboBox *m_page;
    QComboBox *m_orientation;
    QComboBox *m_pagination;
    QComboBox *m_savedSearch;
    QRadioButton *m_filterOption;
    int m_collectionId;
    MetadataEngine *m_metadataEngine;
    bool m_printCancelled;
};

#endif // PRINTDIALOG_H
