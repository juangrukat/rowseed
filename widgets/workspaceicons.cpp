#include "workspaceicons.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPixmapCache>
#include <QPushButton>
#include <QVBoxLayout>

#ifdef Q_OS_MACOS
QPixmap macSystemSymbol(const QString &name);
#endif

namespace {
const QMap<QString, uint> &materialCatalog()
{
    static const auto catalog = [] {
        QFile file(":/material-icons/MaterialIcons-Regular.codepoints");
        QMap<QString, uint> entries;
        if (file.open(QIODevice::ReadOnly)) {
            while (!file.atEnd()) {
                const auto pair = file.readLine().trimmed().split(' ');
                bool valid = false;
                if (pair.size() == 2) {
                    const uint codepoint = pair.at(1).toUInt(&valid, 16);
                    if (valid)
                        entries.insert(QString::fromUtf8(pair.at(0)), codepoint);
                }
            }
        }
        return entries;
    }();
    return catalog;
}

QString materialFamily()
{
    static const QString family = [] {
        const int id = QFontDatabase::addApplicationFont(":/material-icons/MaterialIcons-Regular.ttf");
        return QFontDatabase::applicationFontFamilies(id).value(0);
    }();
    return family;
}

QPixmap glyphPixmap(const QString &character, const QString &family, const QColor &color)
{
    const auto key = "rowseed-glyph:" + family + ":" + color.name() + ":" + character;
    QPixmap image;
    if (QPixmapCache::find(key, &image))
        return image;
    image = QPixmap(48, 48);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = QApplication::font();
    if (!family.isEmpty())
        font.setFamily(family);
    font.setPixelSize(36);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(image.rect(), Qt::AlignCenter, character);
    painter.end();
    QPixmapCache::insert(key, image);
    return image;
}

QIcon glyph(const QString &character, const QString &family)
{
    if (character.isEmpty())
        return {};
    const auto palette = QApplication::palette();
    QIcon result(glyphPixmap(character, family, palette.color(QPalette::WindowText)));
    const auto selected = glyphPixmap(character, family, palette.color(QPalette::HighlightedText));
    result.addPixmap(selected, QIcon::Selected);
    result.addPixmap(selected, QIcon::Normal, QIcon::On);
    return result;
}
}

QIcon WorkspaceIcons::icon(const QJsonObject &definition)
{
    const auto kind = definition.value("kind").toString();
    const auto value = definition.value("value").toString();
    if (kind == "material") {
        const uint character = materialCatalog().value(value);
        if (character && !materialFamily().isEmpty())
            return glyph(QString::fromUcs4(&character, 1), materialFamily());
    } else if (kind == "emoji") {
        return glyph(value, {});
    } else if (kind == "sf") {
#ifdef Q_OS_MACOS
        auto image = macSystemSymbol(value);
        if (!image.isNull()) {
            QPainter tint(&image);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(image.rect(), QApplication::palette().color(QPalette::WindowText));
            tint.end();
            return QIcon(image);
        }
#endif
        return icon({{"kind", "material"}, {"value", "folder"}});
    }
    return {};
}

QIcon WorkspaceIcons::material(const QString &name)
{
    return icon({{"kind", "material"}, {"value", name}});
}

QJsonObject WorkspaceIcons::choose(QWidget *parent, const QJsonObject &current, bool &accepted)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Choose an icon"));
    dialog.resize(450, 425);
    auto *layout = new QVBoxLayout(&dialog);
    auto *source = new QComboBox(&dialog);
    source->addItem(QObject::tr("Material Icons"), "material");
    source->addItem(QObject::tr("Emoji"), "emoji");
#ifdef Q_OS_MACOS
    if (!macSystemSymbol("folder").isNull())
        source->addItem(QObject::tr("SF Symbols"), "sf");
#endif
    auto *search = new QLineEdit(&dialog);
    auto *items = new QListWidget(&dialog);
    items->setIconSize(QSize(24, 24));
    auto *preview = new QLabel(&dialog);
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumHeight(44);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *clear = buttons->addButton(QObject::tr("No icon"), QDialogButtonBox::ResetRole);
    layout->addWidget(source);
    layout->addWidget(search);
    layout->addWidget(preview);
    layout->addWidget(items, 1);
    layout->addWidget(buttons);
    QJsonObject selected;

    const QStringList suggestedEmoji = QString("🌱 📚 📋 🔎 🗃️ 📦 🎨 🎵 📷 🧾 🏷️ 📅 🛠️ 🧪 🗺️ 💡 🏡 ✅ 📌 🧭").split(' ');
    const QStringList suggestedSymbols = QString("archivebox bookmark calendar camera checkmark.circle clock doc folder folder.fill globe heart list.bullet map mic note pencil photo pin shippingbox square.stack star tag tray").split(' ');
    const auto currentIcon = [&] {
        const auto kind = source->currentData().toString();
        const QString value = items->currentItem() ? items->currentItem()->data(Qt::UserRole).toString()
                                                   : search->text().trimmed();
        return QJsonObject{{"kind", kind}, {"value", value}};
    };
    const auto updatePreview = [&] {
        const auto candidate = currentIcon();
        const auto kind = candidate.value("kind").toString();
        const auto value = candidate.value("value").toString();
        QIcon image;
        if (!value.isEmpty() && value.size() < 96) {
#ifdef Q_OS_MACOS
            if (kind != "sf" || !macSystemSymbol(value).isNull())
#endif
                image = icon(candidate);
        }
        preview->setPixmap(image.pixmap(40, 40));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!image.isNull());
    };
    const auto updateList = [&] {
        items->clear();
        const auto kind = source->currentData().toString();
        const auto query = search->text().trimmed();
        search->setPlaceholderText(kind == "emoji" ? QObject::tr("Paste an emoji")
                                   : kind == "sf" ? QObject::tr("Search or type a symbol name")
                                                  : QObject::tr("Search icons"));
        const auto addItem = [&](const QString &name) {
            auto *item = new QListWidgetItem(icon({{"kind", kind}, {"value", name}}), name, items);
            item->setData(Qt::UserRole, name);
        };
        if (kind == "material") {
            int shown = 0;
            const auto &catalog = materialCatalog();
            for (auto it = catalog.cbegin(); it != catalog.cend() && shown < 300; ++it) {
                if (it.key().contains(query, Qt::CaseInsensitive)) {
                    addItem(it.key());
                    ++shown;
                }
            }
        } else {
            for (const auto &entry : kind == "emoji" ? suggestedEmoji : suggestedSymbols)
                if (entry.contains(query, Qt::CaseInsensitive))
                    addItem(entry);
        }
        if (!query.isEmpty()) {
            for (int row = 0; row < items->count(); ++row) {
                if (items->item(row)->text() == query) {
                    items->setCurrentRow(row);
                    break;
                }
            }
        }
        updatePreview();
    };
    QObject::connect(source, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, [&] {
        if (search->text().isEmpty())
            updateList();
        else
            search->clear();
    });
    QObject::connect(search, &QLineEdit::textChanged, &dialog, updateList);
    QObject::connect(items, &QListWidget::itemSelectionChanged, &dialog, updatePreview);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        selected = currentIcon();
        dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(clear, &QPushButton::clicked, &dialog, [&] {
        selected = {};
        dialog.accept();
    });
    source->setCurrentIndex(qMax(0, source->findData(current.value("kind").toString())));
    search->setText(current.value("value").toString());
    updateList();
    accepted = dialog.exec() == QDialog::Accepted;
    return selected;
}
