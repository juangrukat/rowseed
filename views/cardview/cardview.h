#ifndef CARDVIEW_H
#define CARDVIEW_H

#include <QListView>

class CardView : public QListView
{
    Q_OBJECT

public:
    explicit CardView(QWidget *parent = nullptr);
    void setModel(QAbstractItemModel *model) override;

    void setCardWidth(int width);
    int cardWidth() const { return m_width; }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

signals:
    void recordActivated(int row);
    void favoriteRequested(const QModelIndex &field);

private:
    int m_width = 232;
};

#endif // CARDVIEW_H
