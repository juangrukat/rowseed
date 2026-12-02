#include "cardview.h"

#include "../../components/filemanager.h"
#include "../../components/metadataengine.h"
#include "../../utils/cascadechoices.h"
#include "../../utils/metadatapropertiesparser.h"

#include <QApplication>
#include <QDateTime>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QStyledItemDelegate>

namespace {

class CardViewDelegate : public QStyledItemDelegate
{
public:
    explicit CardViewDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(232, 236);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect card = option.rect.adjusted(6, 6, -6, -6);
        const bool selected = option.state & QStyle::State_Selected;
        const bool hovered = option.state & QStyle::State_MouseOver;

        QPainterPath path;
        path.addRoundedRect(card, 10, 10);
        painter->fillPath(path, option.palette.color(QPalette::Base));

        QPen borderPen(selected ? option.palette.color(QPalette::Highlight)
                                : hovered ? option.palette.color(QPalette::Mid)
                                          : option.palette.color(QPalette::Midlight),
                       selected ? 2.0 : 1.0);
        painter->setPen(borderPen);
        painter->drawPath(path);

        const auto *model = index.model();
        auto &meta = MetadataEngine::getInstance();
        const int colCount = model ? model->columnCount() : 0;
        const int row = index.row();

        // Find first image/gallery thumbnail, title, and up to 3 summary lines
        int thumbFileId = 0;
        QString title;
        QStringList details;

        for (int col = 1; col < colCount; ++col) {
            const auto type = meta.getFieldType(col);
            const QVariant raw = model->index(row, col).data();
            const QString disp = meta.getFieldProperties(MetadataEngine::DisplayProperty, col);
            MetadataPropertiesParser parser(disp);

            if (!thumbFileId && type == MetadataEngine::ImageType && raw.toInt() > 0) {
                thumbFileId = raw.toInt();
                continue;
            }
            if (!thumbFileId && type == MetadataEngine::FilesType && parser.getValue("gallery") == "1") {
                const auto ids = raw.toString().split(',', QString::SkipEmptyParts);
                if (!ids.isEmpty() && ids.first().toInt() > 0)
                    thumbFileId = ids.first().toInt();
                continue;
            }
            if (type == MetadataEngine::TextType && parser.getValue("section") == "1")
                continue;

            QString formatted;
            if (type == MetadataEngine::ProgressType && parser.getValue("rating") == "1") {
                int max = qBound(1, parser.getValue("max").toInt() > 0 ? parser.getValue("max").toInt() : 5, 10);
                int val = qBound(0, raw.toInt(), max);
                for (int i = 0; i < max; ++i)
                    formatted.append(i < val ? QString::fromUtf8("\xE2\x98\x85") : QString::fromUtf8("\xE2\x98\x86"));
            } else if (type == MetadataEngine::NumericType && !raw.toString().isEmpty()) {
                if (parser.getValue("displayMode") == "currency") {
                    QString sym = parser.getValue("currencySymbol");
                    if (sym.isEmpty()) sym = "$";
                    int prec = parser.getValue("precision").toInt();
                    if (prec <= 0) prec = 2;
                    formatted = sym + QLocale().toString(raw.toDouble(), 'f', prec);
                } else if (parser.getValue("displayMode") == "percentage") {
                    formatted = QString::number(raw.toDouble(), 'f', 1) + "%";
                } else {
                    formatted = raw.toString();
                }
            } else if (type == MetadataEngine::ComboboxType) {
                if (CascadeChoices::enabled(disp)) {
                    formatted = CascadeChoices::paths(CascadeChoices::tree(disp)).value(raw.toString());
                } else {
                    const auto items = parser.getValue("items").split(',', QString::SkipEmptyParts);
                    if (parser.getValue("multiSelect") == "1") {
                        QStringList labels;
                        for (const QString &p : raw.toString().split(',', QString::SkipEmptyParts)) {
                            bool ok = false;
                            int idx = p.toInt(&ok);
                            if (ok && idx >= 0 && idx < items.size())
                                labels.append(items.at(idx));
                        }
                        formatted = labels.join(", ");
                    } else {
                        bool ok = false;
                        int idx = raw.toInt(&ok);
                        if (ok && idx >= 0 && idx < items.size())
                            formatted = items.at(idx);
                    }
                    formatted.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";");
                }
            } else if (type == MetadataEngine::CheckboxType) {
                formatted = raw.toBool() ? QObject::tr("Yes") : QObject::tr("No");
            } else if (type == MetadataEngine::DateType && raw.toDateTime().isValid()) {
                formatted = raw.toDateTime().date().toString(Qt::DefaultLocaleShortDate);
            } else if (type == MetadataEngine::TextType || type == MetadataEngine::EmailTextType
                       || type == MetadataEngine::URLTextType) {
                formatted = raw.toString().simplified();
            }

            if (formatted.isEmpty())
                continue;

            if (title.isEmpty()) {
                title = formatted;
            } else if (details.size() < 3) {
                details.append(meta.getFieldName(col) + ": " + formatted);
            }
        }

        // Top thumbnail banner
        const QRect thumbRect(card.left() + 1, card.top() + 1, card.width() - 2, 112);
        painter->save();
        QPainterPath clipPath;
        clipPath.addRoundedRect(card.adjusted(1, 1, -1, -1), 9, 9);
        painter->setClipPath(clipPath);
        painter->fillRect(thumbRect, option.palette.color(QPalette::AlternateBase));

        if (thumbFileId > 0) {
            QString name, hash, orig;
            QDateTime added;
            if (meta.getContentFile(thumbFileId, name, hash, added, orig) && !hash.isEmpty()) {
                QPixmap pix;
                const QString cacheKey = "card_" + hash;
                if (!QPixmapCache::find(cacheKey, &pix)) {
                    FileManager fm;
                    QPixmap loaded(fm.getFilesDirectory() + hash);
                    if (!loaded.isNull()) {
                        pix = loaded.scaled(thumbRect.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
                        QPixmapCache::insert(cacheKey, pix);
                    }
                }
                if (!pix.isNull()) {
                    const QRect src((pix.width() - thumbRect.width()) / 2,
                                    (pix.height() - thumbRect.height()) / 2,
                                    thumbRect.width(), thumbRect.height());
                    painter->drawPixmap(thumbRect, pix, src);
                }
            }
        } else {
            painter->setPen(option.palette.color(QPalette::Mid));
            QFont iconFont = painter->font();
            iconFont.setPointSize(20);
            painter->setFont(iconFont);
            painter->drawText(thumbRect, Qt::AlignCenter, title.isEmpty() ? "#" : title.left(1).toUpper());
        }
        painter->restore();

        // Title & details
        QRect textRect(card.left() + 10, thumbRect.bottom() + 8, card.width() - 20, 22);
        QFont titleFont = option.font;
        titleFont.setBold(true);
        titleFont.setPointSize(titleFont.pointSize() + 1);
        painter->setFont(titleFont);
        painter->setPen(option.palette.color(QPalette::Text));
        const QFontMetrics titleFm(titleFont);
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                          titleFm.elidedText(title.isEmpty() ? QObject::tr("Record #%1").arg(row + 1) : title,
                                             Qt::ElideRight, textRect.width()));

        QFont detailFont = option.font;
        detailFont.setPointSize(qMax(9, detailFont.pointSize() - 1));
        painter->setFont(detailFont);
        painter->setPen(option.palette.color(QPalette::Mid));
        const QFontMetrics detailFm(detailFont);
        int y = textRect.bottom() + 4;
        for (const QString &line : details) {
            QRect lineRect(card.left() + 10, y, card.width() - 20, 18);
            painter->drawText(lineRect, Qt::AlignLeft | Qt::AlignVCenter,
                              detailFm.elidedText(line, Qt::ElideRight, lineRect.width()));
            y += 19;
        }

        painter->restore();
    }
};

} // namespace

CardView::CardView(QWidget *parent)
    : QListView(parent)
{
    setViewMode(QListView::IconMode);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setUniformItemSizes(true);
    setSpacing(6);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setMouseTracking(true);
    setItemDelegate(new CardViewDelegate(this));

    connect(this, &QListView::doubleClicked, this, [this](const QModelIndex &idx) {
        if (idx.isValid())
            emit recordActivated(idx.row());
    });
}

void CardView::setModel(QAbstractItemModel *model)
{
    QListView::setModel(model);
    if (model && model->columnCount() > 1)
        setModelColumn(1);
}
