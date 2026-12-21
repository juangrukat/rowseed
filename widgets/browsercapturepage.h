#ifndef BROWSERCAPTUREPAGE_H
#define BROWSERCAPTUREPAGE_H

#include <QWidget>

class BrowserCapturePage : public QWidget
{
    Q_OBJECT

public:
    explicit BrowserCapturePage(const QString &executable, QWidget *parent = nullptr);
};

#endif // BROWSERCAPTUREPAGE_H
