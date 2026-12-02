#ifndef CASCADEPICKER_H
#define CASCADEPICKER_H

#include <QJsonArray>
#include <QMap>
#include <QToolButton>

class CascadePicker : public QToolButton
{
    Q_OBJECT

public:
    explicit CascadePicker(QWidget *parent = nullptr);
    void setChoices(const QJsonArray &choices);
    void setValue(const QString &id);
    QString value() const { return m_id; }

signals:
    void selectionEdited();

private:
    void addChoices(QMenu *menu, const QJsonArray &choices);
    QString m_id;
    QMap<QString, QString> m_paths;
};

#endif
