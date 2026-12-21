#pragma once

#include <QWidget>

class McpSetupPage final : public QWidget
{
public:
    explicit McpSetupPage(const QString &executable, QWidget *parent = nullptr);
};
