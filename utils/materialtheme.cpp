#include "materialtheme.h"

#include "../components/settingsmanager.h"

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QPalette>
#include <QStyle>

void applyMaterialTheme(QApplication &app, const QString &mode)
{
    static const bool systemDark = app.palette().color(QPalette::Window).lightness() < 128;

    QString resolvedMode = mode;
    if (resolvedMode.isEmpty()) {
        SettingsManager settings;
        resolvedMode = settings.restoreProperty("theme", "appearance").toString();
    }

    bool dark = systemDark;
    if (resolvedMode == "dark")
        dark = true;
    else if (resolvedMode == "light")
        dark = false;

    QPalette palette = app.style() ? app.style()->standardPalette() : app.palette();
    const QColor surface(dark ? "#1C242D" : "#F6F8FA");
    const QColor container(dark ? "#24303B" : "#EBF0F4");
    const QColor base(dark ? "#151C24" : "#FFFFFF");
    const QColor foreground(dark ? "#EBF1F7" : "#1C2A39");
    const QColor accent(dark ? "#62D6C2" : "#096D63");

    palette.setColor(QPalette::Window, surface);
    palette.setColor(QPalette::WindowText, foreground);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, container);
    palette.setColor(QPalette::ToolTipBase, container);
    palette.setColor(QPalette::ToolTipText, foreground);
    palette.setColor(QPalette::Text, foreground);
    palette.setColor(QPalette::Button, container);
    palette.setColor(QPalette::ButtonText, foreground);
    palette.setColor(QPalette::BrightText, dark ? QColor("#FFFFFF") : QColor("#000000"));
    palette.setColor(QPalette::Mid, dark ? QColor("#B2C1CE") : QColor("#506478"));
    palette.setColor(QPalette::Midlight, dark ? QColor("#374655") : QColor("#D3DEE6"));
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, dark ? QColor("#0F172A") : QColor("#FFFFFF"));
    palette.setColor(QPalette::Link, accent);
    palette.setColor(QPalette::Disabled, QPalette::Text, palette.color(QPalette::Mid));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, palette.color(QPalette::Mid));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, palette.color(QPalette::Mid));
    app.setPalette(palette);

    QFile styles(":/material.qss");
    if (styles.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(styles.readAll()));
}
