#include <QMutex>
#include <QRegularExpression>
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
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QDrag>
#include <QDesktopServices>
#include <QDialog>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QShortcut>
#include <QPushButton>
#include <QSlider>
#include <QMimeDatabase>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QMediaPlayer>
#include <QVideoSink>
#include <QVideoFrame>
#include <QAudioOutput>
#endif
#include <QMimeData>
#include <QStyledItemDelegate>

namespace {

// Cache hits refresh recency at most once per hour. Sweep on first use
// and after each 8 MiB of new thumbnails, off the GUI thread.
void trimProxies(const QDir &dir, qint64 written)
{
    static QMutex mutex;
    QMutexLocker guard(&mutex);
    constexpr qint64 interval = 8*1024*1024;
    static qint64 pending = interval;
    pending += written;
    if (pending < interval || QFileInfo(dir.path()).isSymLink()) return;
    pending = 0;
    const QRegularExpression proxy("^[0-9a-f]{64}[.]png$");
    const auto files = dir.entryInfoList({"*.png"},QDir::Files | QDir::NoSymLinks,QDir::Time);
    qint64 used = 0;
    for (const auto &file : files) {
        if (!proxy.match(file.fileName()).hasMatch()) continue;
        used += file.size();
        if (used > 248*1024*1024) QFile::remove(file.absoluteFilePath());
    }
}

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
        cascades.clear();
        paths.clear();
        failed.clear();
        pending.clear();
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
            const auto props = meta.getFieldProperties(MetadataEngine::DisplayProperty, col);
            displays.append(MetadataPropertiesParser(props));
            if (types.last() == MetadataEngine::ComboboxType && CascadeChoices::enabled(props))
                cascades.insert(col, CascadeChoices::paths(CascadeChoices::tree(props)));
        }
    }

    int favoriteColumn = 0;

    QPixmap thumbnail(const QString &path, const QModelIndex &index) const
    {
        // The workspace assigns each attachment its own immutable file name.
        if (auto *cached = thumbnails.object(path))
            return *cached;
        if (loading.contains(path) || failed.contains(path)) return {};
        if (loading.size() >= 4) {
            pending.insert(path,index);
            return {};
        }
        pending.remove(path);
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
            // Discard stale work after rapid scrolling.
            while (!pending.isEmpty() && loading.size() < 4) {
                const auto it = pending.begin();
                const auto next = it.value();
                const auto file = it.key();
                pending.erase(it);
                if (next.isValid() && next.model() == view->model()
                    && view->viewport()->rect().intersects(view->visualRect(next)))
                    thumbnail(file,next);
            }
            view->viewport()->update();
        });
        watcher->setFuture(QtConcurrent::run([path]() -> QImage {
            const QFileInfo source(path);
            if (!source.isFile()) return {};
            const auto identity = path.toUtf8() + ':' + QByteArray::number(source.size())
                + ':' + QByteArray::number(source.lastModified().toMSecsSinceEpoch());
            const QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/cards-480");
            const QString proxy = cache.filePath(QString::fromLatin1(
                QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex()) + ".png");
            trimProxies(cache,0);
            if (QFile::exists(proxy) && !QFileInfo(proxy).isSymLink()) {
                QImage image(proxy);
                if (!image.isNull()) {
                    QFile entry(proxy);
                    const auto now = QDateTime::currentDateTimeUtc();
                    if (QFileInfo(proxy).lastModified().secsTo(now) > 3600 && entry.open(QIODevice::ReadWrite))
                        entry.setFileTime(now,QFileDevice::FileModificationTime);
                    return image;
                }
            }
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const auto original = reader.size();
            if (!original.isValid())
                return {};
            const QSize bounds(480, 480);
            if (original.width() > bounds.width() || original.height() > bounds.height())
                reader.setScaledSize(original.scaled(bounds, Qt::KeepAspectRatio));
            auto image = reader.read();
            if (!image.isNull() && QDir().mkpath(cache.path())) {
                QSaveFile output(proxy);
                if (output.open(QIODevice::WriteOnly) && image.save(&output, "PNG") && output.commit())
                    trimProxies(cache,QFileInfo(proxy).size());
            }
            return image;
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
            const auto &parser = displays.at(col - 1);
            if (parser.getValue("secret") == "1") continue;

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
                if (cascades.contains(col)) {
                    formatted = cascades.value(col).value(raw.toString());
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
            if (!paths.contains(thumbFileId)) {
                QString name, hash, orig;
                QDateTime added;
                if (meta.getContentFile(thumbFileId, name, hash, added, orig) && !hash.isEmpty())
                    paths.insert(thumbFileId, FileManager().getFilesDirectory() + hash);
            }
            if (paths.contains(thumbFileId)) pix = thumbnail(paths.value(thumbFileId),index);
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
    QVector<MetadataPropertiesParser> displays;
    QHash<int, QMap<QString, QString>> cascades;
    mutable QHash<int, QString> paths;
    mutable QCache<QString, QPixmap> thumbnails{64 * 1024}; // KiB
    mutable QHash<QString,QPersistentModelIndex> pending;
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
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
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
        if (event->key() == Qt::Key_Space && previewCurrent()) {
            event->accept();
            return;
        }
        emit recordActivated(currentIndex().row());
        event->accept();
        return;
    }
    QListView::keyPressEvent(event);
}

QList<QUrl> CardView::attachmentUrls(const QModelIndex &index)
{
    if (!index.isValid()) return {};
    auto &meta = MetadataEngine::getInstance();
    QList<QUrl> urls;
    const QDir dir(FileManager().getFilesDirectory());
    for (int col = 1; col < index.model()->columnCount(); ++col) {
        const auto type = meta.getFieldType(col);
        if (type != MetadataEngine::FilesType && type != MetadataEngine::ImageType) continue;
        for (const auto &part : index.sibling(index.row(), col).data().toString().split(',', Qt::SkipEmptyParts)) {
            QString name, stored, origin;
            QDateTime added;
            if (!meta.getContentFile(part.toInt(), name, stored, added, origin)) continue;
            const QFileInfo info(dir.filePath(stored));
            if (info.isFile() && !info.isSymLink() && info.absoluteDir() == dir)
                urls.append(QUrl::fromLocalFile(info.absoluteFilePath()));
        }
    }
    return urls;
}

void CardView::startDrag(Qt::DropActions)
{
    const auto urls = attachmentUrls(currentIndex());
    if (urls.isEmpty()) return;
    auto *mime = new QMimeData;
    mime->setUrls(urls);
    QDrag drag(this);
    drag.setMimeData(mime);
    drag.exec(Qt::CopyAction);
}

bool CardView::previewCurrent()
{
    return previewUrls(this,attachmentUrls(currentIndex()));
}

bool CardView::previewUrls(QWidget *parent, const QList<QUrl> &urls)
{
    if (urls.isEmpty()) return false;
    int position = 0;
    for (;;) {
        const auto url = urls.at(position);
        const auto path = url.toLocalFile();
        QDialog dialog(parent);
        dialog.setWindowTitle(tr("Quick Preview · %1 of %2").arg(position+1).arg(urls.size()));
        dialog.resize(880,640);
        auto *layout = new QVBoxLayout(&dialog);
        auto *area = new QScrollArea;
        area->setAlignment(Qt::AlignCenter);
        auto *image = new QLabel;
        image->setAlignment(Qt::AlignCenter);
        area->setWidget(image);
        layout->addWidget(area,1);
        auto *bar = new QHBoxLayout;
        layout->addLayout(bar);
        const auto mime = QMimeDatabase().mimeTypeForFile(path).name();
        QImageReader reader(path);
        reader.setAutoTransform(true);
        if (reader.canRead() && reader.size().isValid()) {
            const auto bounds = reader.size().boundedTo(QSize(2560,2560));
            reader.setScaledSize(reader.size().scaled(bounds, Qt::KeepAspectRatio));
            const auto original = QPixmap::fromImage(reader.read());
            if (original.isNull()) return false;
            auto *zoom = new QSlider(Qt::Horizontal);
            zoom->setRange(5,300);
            connect(zoom,&QSlider::valueChanged,image,[original,image](int percent) {
                image->setPixmap(original.scaled(original.size()*percent/100,Qt::KeepAspectRatio,Qt::SmoothTransformation));
                image->adjustSize();
            });
            zoom->setValue(qMax(6,qMin(100,qMin(83000/original.width(),53000/original.height()))));
            bar->addWidget(new QLabel(tr("Zoom")));
            bar->addWidget(zoom,1);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        } else if (mime.startsWith("audio/") || mime.startsWith("video/")) {
            auto *player = new QMediaPlayer(&dialog);
            player->setAudioOutput(new QAudioOutput(player));
            auto *sink = new QVideoSink(player);
            player->setVideoSink(sink);
            area->setWidgetResizable(true);
            image->setText(tr("Audio playback"));
            connect(sink,&QVideoSink::videoFrameChanged,image,[area,image](const QVideoFrame &frame) {
                if (frame.isValid())
                    image->setPixmap(QPixmap::fromImage(frame.toImage()).scaled(area->viewport()->size(),Qt::KeepAspectRatio));
            });
            auto *pause = new QPushButton(tr("Play / Pause"));
            auto *seek = new QSlider(Qt::Horizontal);
            bar->addWidget(pause);
            bar->addWidget(seek,1);
            connect(pause,&QPushButton::clicked,player,[player] {
                if (player->playbackState() == QMediaPlayer::PlayingState) player->pause();
                else player->play();
            });
            connect(player,&QMediaPlayer::durationChanged,seek,&QSlider::setMaximum);
            connect(player,&QMediaPlayer::positionChanged,seek,&QSlider::setValue);
            connect(seek,&QSlider::sliderMoved,player,&QMediaPlayer::setPosition);
            connect(player,&QMediaPlayer::errorOccurred,image,[image] { image->setText(tr("Playback unavailable.")); });
            player->setSource(url);
            player->play();
#endif
        } else if (mime == "application/pdf") {
            if (urls.size() == 1) return QDesktopServices::openUrl(url);
            auto *open = new QPushButton(tr("Open PDF"));
            connect(open,&QPushButton::clicked,&dialog,[url] { QDesktopServices::openUrl(url); });
            area->setWidget(open);
        } else {
            if (urls.size() == 1) return false;
            image->setText(tr("Preview unavailable"));
            image->adjustSize();
        }
        if (urls.size() > 1) {
            for (int step : {-1,1}) {
                auto *button = new QPushButton(step < 0 ? tr("Previous") : tr("Next"));
                button->setShortcut(QKeySequence(step < 0 ? Qt::Key_Left : Qt::Key_Right));
                connect(button,&QPushButton::clicked,&dialog,[&dialog,step] { dialog.done(10+step); });
                bar->addWidget(button);
            }
        }
        auto *close = new QPushButton(tr("Close"));
        bar->addWidget(close);
        connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
        auto *shortcut = new QShortcut(QKeySequence(Qt::Key_Space),&dialog);
        connect(shortcut,&QShortcut::activated,&dialog,&QDialog::accept);
        const int result = dialog.exec();
        if (result != 9 && result != 11) return true;
        position = (position+result-10+urls.size()) % urls.size();
    }
}
