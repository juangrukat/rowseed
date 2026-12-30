#pragma once
#include "../components/organizer.h"
#include <QDialog>

class QCalendarWidget;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStringListModel;
class QTabBar;
class QTreeWidget;

class ExploreDialog : public QDialog
{
public:
    explicit ExploreDialog(QWidget *parent = nullptr);
    int collection = 0, record = 0;
    bool changed = false;
private:
    void reload();
    void refresh();
    void showBoard(const QList<int> &matches);
    void openRecord(int index);
    void editTags();
    void analyze();
    void suggest();
    void saved(const QString &error);

    enum Mode { Records, Files, Calendar, Board, Timeline };
    QTabBar *tabs;
    QLineEdit *search, *tag;
    QComboBox *scope, *operation;
    QTreeWidget *results;
    QCalendarWidget *calendar;
    QScrollArea *board;
    QWidget *fileTools;
    QPushButton *scan, *duplicates, *similar, *apply, *open, *more;
    QLabel *summary;
    QStringListModel *tags;
    QList<Organizer::Record> rows, previousTags;
    QPushButton *undoTags;
    QColor filterColor;
    QMap<QString, Organizer::Analysis> analyses;
    QMap<QByteArray, int> copies;
    QString reference;
    int limit = 500;
};
