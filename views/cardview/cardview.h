#ifndef CARDVIEW_H
#define CARDVIEW_H

#include <QListView>

class CardView : public QListView
{
    Q_OBJECT

public:
    explicit CardView(QWidget *parent = nullptr);
    void setModel(QAbstractItemModel *model) override;

    static QList<QUrl> attachmentUrls(const QModelIndex &index);
    static bool previewUrls(QWidget *parent, const QList<QUrl> &urls);
    void setCardWidth(int width);
    int cardWidth() const { return m_width; }

protected:
    void startDrag(Qt::DropActions actions) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

signals:
    void recordActivated(int row);
    void favoriteRequested(const QModelIndex &field);

private:
    bool previewCurrent();
    int m_width = 232;
};

#endif // CARDVIEW_H
