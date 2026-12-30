/**
  * \class TextFieldWizard
  * \brief Wizard class for creation and configuration of text type fields
  * \author Giorgio Wicklein - GIOWISYS Software
  * \date 20/07/2012
  */

#ifndef TEXTFIELDWIZARD_H
#define TEXTFIELDWIZARD_H


//-----------------------------------------------------------------------------
// Headers
//-----------------------------------------------------------------------------

#include "abstractfieldwizard.h"


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------

namespace Ui {
class TextFieldWizard;
}
class QLineEdit;
class QCheckBox;
class QComboBox;
class QGroupBox;


//-----------------------------------------------------------------------------
// TextFieldWizard
//-----------------------------------------------------------------------------

class TextFieldWizard : public AbstractFieldWizard
{
    Q_OBJECT
    
public:
    explicit TextFieldWizard(const QString &fieldName,
                             QWidget *parent = nullptr,
                             AbstractFieldWizard::EditMode editMode
                             = AbstractFieldWizard::NewEditMode);
    ~TextFieldWizard();

    void setVariant(const QString &variant);
    void getFieldProperties(QString &displayProperties,
                            QString &editProperties,
                            QString &triggerProperties);
    void loadField(const int fieldId, const int collectionId);
    
private:
    Ui::TextFieldWizard *ui;
    QString m_variant;
    QGroupBox *m_extraBox;
    QLineEdit *m_defaultValueEdit;
    QCheckBox *m_autoIncCheckBox;
    QGroupBox *m_formulaBox;
    QLineEdit *m_formulaEdit;
    QGroupBox *m_relationBox;
    QComboBox *m_relationLink, *m_relationTarget, *m_operation;
    QComboBox *m_visibleWhen;
    QLineEdit *m_visibleValue;
    QGroupBox *m_linkBox;
    QComboBox *m_linkCollectionCombo;
    QComboBox *m_linkDisplayCombo;
    QGroupBox *m_subtableBox;
    QLineEdit *m_subtableColsEdit;
    QGroupBox *m_buttonBox;
    QLineEdit *m_buttonLabelEdit;
    QComboBox *m_buttonActionCombo;
};

#endif // TEXTFIELDWIZARD_H
