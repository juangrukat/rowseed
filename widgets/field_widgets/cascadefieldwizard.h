#ifndef CASCADEFIELDWIZARD_H
#define CASCADEFIELDWIZARD_H

#include "abstractfieldwizard.h"

class QTreeWidget;
class QTreeWidgetItem;

class CascadeFieldWizard : public AbstractFieldWizard
{
    Q_OBJECT

public:
    CascadeFieldWizard(const QString &name, QWidget *parent, EditMode mode);
    void getFieldProperties(QString &display, QString &edit, QString &trigger) override;
    void loadField(int fieldId, int collectionId) override;

private:
    void addOption(QTreeWidgetItem *parent);
    QTreeWidget *m_options;
};

#endif
