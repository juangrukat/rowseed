#ifndef CARDVIEW_H
#define CARDVIEW_H

#include <QListView>

class CardView : public QListView
{
    Q_OBJECT

public:
    explicit CardView(QWidget *parent = nullptr);
    void setModel(QAbstractItemModel *model) override;

signals:
    void recordActivated(int row);
};

#endif // CARDVIEW_H
