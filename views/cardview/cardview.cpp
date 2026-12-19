#include "cardview.h"

#include "../../components/filemanager.h"
#include "../../components/metadataengine.h"
#include "../../utils/cascadechoices.h"
#include "../../utils/metadatapropertiesparser.h"

#include <QApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QMouseEvent>
#include "../../components/collectionpreferences.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QSet>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QCache>
#include <QStyledItemDelegate>

namespace {

QRect favoriteBadge(const QRect &cell)
{
    return QRect(cell.right() - 41, cell.top() + 15, 26, 26);
}

class CardViewDelegate : public QStyledItemDelegate
{
public:
    explicit CardViewDelegate(CardView *parent) : QStyledItemDelegate(parent), view(parent) {}

    void loadFields(QAbstractItemModel *model)
    {
        favoriteColumn = 0;
        types.clear();
        displays.clear();
        failed.clear();
        if (!model)
            return;
        auto &meta = MetadataEngine::getInstance();
        const int id = meta.getCurrentCollectionId();
        const int favoriteId = CollectionPreferences::load(id, "library", "fields").value("favorite").toInt();
        for (int col = 1; col < model->columnCount(); ++col) {
            if (favoriteId > 0 && meta.stableFieldId(id, col) == favoriteId
                    && meta.getFieldType(col) == MetadataEngine::CheckboxType)
                favoriteColumn = col;
            types.append(meta.getFieldType(col));
            displays.append(meta.getFieldProperties(MetadataEngine::DisplayProperty, col));
        }
    }

    int favoriteColumn = 0;

    QPixmap thumbnail(const QString &path) const
    {
        // The workspace assigns each attachment its own immutable file name.
        if (auto *cached = thumbnails.object(path))
            return *cached;
        if (loading.size() >= 4 || loading.contains(path) || failed.contains(path))
            return {};
        loading.insert(path);
        auto *watcher = new QFutureWatcher<QImage>(view);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, path] {
            const auto image = watcher->result();
            watcher->deleteLater();
            loading.remove(path);
            if (image.isNull()) {
                failed.insert(path);
            } else {
                thumbnails.insert(path, new QPixmap(QPixmap::fromImage(image)),
                                  qMax(1, image.width() * image.height() * 4 / 1024));
            }
            view->viewport()->update();
        });
        watcher->setFuture(QtConcurrent::run([path]() -> QImage {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const auto original = reader.size();
            if (!original.isValid())
                return {};
            const QSize bounds(640, 640);
            if (original.width() > bounds.width() || original.height() > bounds.height())
                reader.setScaledSize(original.scaled(bounds, Qt::KeepAspectRatio));
            return reader.read();
        }));
        return {};
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(view->cardWidth(), view->cardWidth() / 2 + 120);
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
        const int colCount = model ? qMin(model->columnCount(), types.size() + 1) : 0;
        const int row = index.row();

        // Find first image/gallery thumbnail, title, and up to 3 summary lines
        int thumbFileId = 0;
        bool favorite = false;
        QString title;
        QStringList details;

        for (int col = 1; col < colCount; ++col) {
            const auto type = types.at(col - 1);
            const QVariant raw = model->index(row, col).data();
            const QString disp = displays.at(col - 1);
            MetadataPropertiesParser parser(disp);

            if (!thumbFileId && type == MetadataEngine::ImageType && raw.toInt() > 0) {
                thumbFileId = raw.toInt();
                continue;
            }
            if (!thumbFileId && type == MetadataEngine::FilesType && parser.getValue("gallery") == "1") {
                const auto ids = raw.toString().split(',', Qt::SkipEmptyParts);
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
                    const auto items = parser.getValue("items").split(',', Qt::SkipEmptyParts);
                    if (parser.getValue("multiSelect") == "1") {
                        QStringList labels;
                        for (const QString &p : raw.toString().split(',', Qt::SkipEmptyParts)) {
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
                if (col == favoriteColumn) {
                    favorite = raw.toBool();
                    continue;
                }
                formatted = raw.toBool() ? QObject::tr("Yes") : QObject::tr("No");
            } else if (type == MetadataEngine::DateType && raw.toDateTime().isValid()) {
                formatted = QLocale().toString(raw.toDateTime().date(), QLocale::ShortFormat);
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
        const QRect thumbRect(card.left() + 1, card.top() + 1, card.width() - 2, view->cardWidth() / 2 - 4);
        painter->save();
        QPainterPath clipPath;
        clipPath.addRoundedRect(card.adjusted(1, 1, -1, -1), 9, 9);
        painter->setClipPath(clipPath);
        painter->fillRect(thumbRect, option.palette.color(QPalette::AlternateBase));

        QPixmap pix;
        if (thumbFileId > 0) {
            QString name, hash, orig;
            QDateTime added;
            if (meta.getContentFile(thumbFileId, name, hash, added, orig) && !hash.isEmpty())
                pix = thumbnail(FileManager().getFilesDirectory() + hash);
        }
        if (!pix.isNull()) {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            const QSize source = thumbRect.size().scaled(pix.size(), Qt::KeepAspectRatio);
            QRect crop(QPoint(), source);
            crop.moveCenter(pix.rect().center());
            painter->drawPixmap(thumbRect, pix, crop);
        } else {
            const auto extension = QFileInfo(title).suffix().toUpper();
            const bool file = !extension.isEmpty() && extension.size() <= 5;
            QFont iconFont = painter->font();
            iconFont.setPixelSize(file ? 18 : 30);
            iconFont.setBold(true);
            painter->setFont(iconFont);
            painter->setPen(option.palette.color(QPalette::Mid));
            painter->drawText(thumbRect, Qt::AlignCenter,
                              file ? extension : title.isEmpty() ? "#" : title.left(1).toUpper());
        }
        if (favoriteColumn) {
            const QRect badge = favoriteBadge(option.rect);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(19, 32, 42, 205));
            painter->drawEllipse(badge);
            painter->setPen(Qt::white);
            QFont font = option.font;
            font.setPixelSize(16);
            painter->setFont(font);
            painter->drawText(badge, Qt::AlignCenter, favorite ? "♥" : "♡");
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
private:
    CardView *view;
    QVector<MetadataEngine::FieldType> types;
    QStringList displays;
    mutable QCache<QString, QPixmap> thumbnails{64 * 1024}; // KiB
    mutable QSet<QString> loading;
    mutable QSet<QString> failed;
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
    static_cast<CardViewDelegate *>(itemDelegate())->loadFields(model);
    QListView::setModel(model);
    if (model && model->columnCount() > 1)
        setModelColumn(1);
}


void CardView::setCardWidth(int width)
{
    m_width = qBound(168, width, 360);
    doItemsLayout();
    viewport()->update();
}

void CardView::mousePressEvent(QMouseEvent *event)
{
    const auto index = indexAt(event->pos());
    const int col = static_cast<CardViewDelegate *>(itemDelegate())->favoriteColumn;
    if (col && event->button() == Qt::LeftButton && index.isValid()
            && favoriteBadge(visualRect(index)).contains(event->pos())) {
        setCurrentIndex(index);
        emit favoriteRequested(index.sibling(index.row(), col));
        event->accept();
        return;
    }
    QListView::mousePressEvent(event);
}

void CardView::keyPressEvent(QKeyEvent *event)
{
    const int col = static_cast<CardViewDelegate *>(itemDelegate())->favoriteColumn;
    if (col && currentIndex().isValid() && event->key() == Qt::Key_F
            && !event->isAutoRepeat() && event->modifiers() == Qt::NoModifier) {
        emit favoriteRequested(currentIndex().sibling(currentIndex().row(), col));
        event->accept();
        return;
    }
    if (currentIndex().isValid() && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Space)) {
        emit recordActivated(currentIndex().row());
        event->accept();
        return;
    }
    QListView::keyPressEvent(event);
}
