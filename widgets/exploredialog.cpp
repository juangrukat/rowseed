#include "../views/cardview/cardview.h"
#include <QShortcut>
#include "exploredialog.h"
#include "../components/databasemanager.h"
#include <QSqlQuery>
#include <QToolButton>
#include <QMenu>
#include <QCalendarWidget>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStringListModel>
#include <QTabBar>
#include <QTextCharFormat>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>

ExploreDialog::ExploreDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Explore workspace"));
    setObjectName("explore");
    resize(980, 660);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(12);
    auto *bar = new QHBoxLayout;
    auto *heading = new QLabel(tr("Explore"));
    heading->setStyleSheet("font-size:22px; font-weight:600; margin-right:10px");
    bar->addWidget(heading);
    search = new QLineEdit;
    search->setObjectName("workspaceSearch");
    search->setClearButtonEnabled(true);
    search->setPlaceholderText(tr("Search titles, notes, tags, links and filenames"));
    bar->addWidget(search, 1);
    scope = new QComboBox;
    scope->setMaximumWidth(260);
    bar->addWidget(scope);
    auto *savedButton = new QToolButton;
    savedButton->setPopupMode(QToolButton::InstantPopup);
    savedButton->setText(tr("Smart folders"));
    auto *menu = new QMenu(savedButton);
    savedButton->setMenu(menu);
    bar->addWidget(savedButton);
    connect(menu,&QMenu::aboutToShow,this,[this,menu] {
        menu->clear();
        menu->addAction(tr("Save workspace search…"),this,[this] {
            const auto name = QInputDialog::getText(this,tr("Smart folder"),tr("Name")).trimmed();
            if (name.isEmpty()) return;
            QSqlQuery q(DatabaseManager::getInstance().getDatabase());
            if (!q.exec("CREATE TABLE IF NOT EXISTS rowseed_searches(name TEXT PRIMARY KEY,term TEXT,cid INTEGER,mode INTEGER)")) {
                QMessageBox::warning(this,tr("Smart folders"),tr("Could not create search catalog."));
                return;
            }
            q.prepare("INSERT INTO rowseed_searches VALUES(?,?,?,?)");
            q.addBindValue(name);
            q.addBindValue(search->text());
            q.addBindValue(scope->currentData());
            q.addBindValue(tabs->currentIndex());
            if (!q.exec()) QMessageBox::warning(this,tr("Smart folders"),tr("Could not save. Choose a unique name."));
        });
        QSqlQuery q(DatabaseManager::getInstance().getDatabase());
        if (!q.exec("SELECT name,term,cid,mode FROM rowseed_searches ORDER BY name COLLATE NOCASE")) return;
        while (q.next()) {
            const auto name = q.value(0).toString(), term = q.value(1).toString();
            const int cid = q.value(2).toInt(), mode = q.value(3).toInt();
            auto *folder = menu->addMenu(name);
            folder->addAction(tr("Open"),this,[this,term,cid,mode] {
                const int pos = scope->findData(cid);
                if (pos < 0) {
                    summary->setText(tr("The saved collection is empty or unavailable."));
                    return;
                }
                search->setText(term);
                scope->setCurrentIndex(pos);
                tabs->setCurrentIndex(mode);
                refresh();
            });
            folder->addAction(tr("Remove shortcut"),this,[name] {
                QSqlQuery remove(DatabaseManager::getInstance().getDatabase());
                remove.prepare("DELETE FROM rowseed_searches WHERE name=?");
                remove.addBindValue(name);
                remove.exec();
            });
        }
    });
    layout->addLayout(bar);

    tabs = new QTabBar;
    tabs->setExpanding(false);
    tabs->setDrawBase(false);
    for (auto text : {tr("Records"), tr("Files"), tr("Calendar"), tr("Board"), tr("Timeline")})
        tabs->addTab(text);
    layout->addWidget(tabs);
    fileTools = new QWidget;
    auto *tools = new QHBoxLayout(fileTools);
    tools->setContentsMargins(0, 0, 0, 0);
    scan = new QPushButton(tr("Analyze files"));
    scan->setObjectName("analyzeFiles");
    scan->setMinimumWidth(128);
    duplicates = new QPushButton(tr("Exact duplicates"));
    similar = new QPushButton(tr("Similar images"));
    for (auto *button : {scan, duplicates, similar})
        tools->addWidget(button);
    duplicates->setCheckable(true);
    similar->setCheckable(true);
    similar->setToolTip(tr("Select an analyzed image to compare colors and layout."));
#ifdef Q_OS_MACOS
    auto *suggestions = new QPushButton(tr("Suggest tags"));
    tools->addWidget(suggestions);
    connect(suggestions, &QPushButton::clicked, this, &ExploreDialog::suggest);
#endif
    auto *color = new QPushButton(tr("Filter color…"));
    tools->addWidget(color);
    connect(color, &QPushButton::clicked, this, [this, color] {
        if (filterColor.isValid()) {
            filterColor = {};
            color->setText(tr("Filter color…"));
        } else {
            filterColor = QColorDialog::getColor(Qt::white, this, tr("Choose image color"));
            if (!filterColor.isValid()) return;
            color->setText(tr("Clear %1").arg(filterColor.name()));
            if (analyses.isEmpty() && scan->isEnabled()) analyze();
        }
        refresh();
    });
    tools->addStretch();
    layout->addWidget(fileTools);
    auto *content = new QHBoxLayout;
    calendar = new QCalendarWidget;
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    calendar->setMaximumWidth(380);
    content->addWidget(calendar);
    results = new QTreeWidget;
    results->setObjectName("workspaceResults");
    auto *preview = new QShortcut(QKeySequence(Qt::Key_Space),results);
    preview->setContext(Qt::WidgetShortcut);
    connect(tabs,&QTabBar::currentChanged,preview,[preview](int mode) { preview->setEnabled(mode == Files); });
    preview->setEnabled(tabs->currentIndex() == Files);
    connect(preview,&QShortcut::activated,this,[this] {
        if (auto *item = results->currentItem()) {
            const auto path = item->data(0,Qt::UserRole+1).toString();
            if (!path.isEmpty()) CardView::previewUrls(this,{QUrl::fromLocalFile(path)});
        }
    });
    results->setRootIsDecorated(false);
    results->setUniformRowHeights(false);
    results->setSelectionMode(QAbstractItemView::ExtendedSelection);
    results->setIconSize(QSize(54, 46));
    content->addWidget(results, 1);
    board = new QScrollArea;
    board->setWidgetResizable(true);
    content->addWidget(board, 1);
    layout->addLayout(content, 1);
    auto *info = new QHBoxLayout;
    summary = new QLabel;
    summary->setWordWrap(true);
    summary->setTextFormat(Qt::PlainText);
    info->addWidget(summary, 1);
    more = new QPushButton(tr("Show more"));
    info->addWidget(more);
    layout->addLayout(info);
    auto *actions = new QHBoxLayout;
    operation = new QComboBox;
    operation->addItems({tr("Add tag"), tr("Remove tag"), tr("Rename tag")});
    actions->addWidget(operation);
    tag = new QLineEdit;
    tag->setPlaceholderText(tr("Tag for selected records"));
    tags = new QStringListModel(this);
    auto *complete = new QCompleter(tags, tag);
    complete->setCaseSensitivity(Qt::CaseInsensitive);
    tag->setCompleter(complete);
    actions->addWidget(tag, 1);
    apply = new QPushButton(tr("Apply"));
    actions->addWidget(apply);
    undoTags = new QPushButton(tr("Undo tags"));
    undoTags->setEnabled(false);
    actions->addWidget(undoTags);
    connect(undoTags, &QPushButton::clicked, this, [this] {
        const auto error = Organizer::undoTags(previousTags);
        if (error.isEmpty()) {
            previousTags.clear();
            undoTags->setEnabled(false);
        }
        saved(error);
    });
    actions->addStretch();
    auto *close = new QPushButton(tr("Close"));
    actions->addWidget(close);
    open = new QPushButton(tr("Open record"));
    actions->addWidget(open);
    layout->addLayout(actions);
    for (auto *button : findChildren<QPushButton *>())
        button->setAutoDefault(false);

    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(search, &QLineEdit::textChanged, this, [=] { limit = 500; timer->start(65); });
    connect(timer, &QTimer::timeout, this, &ExploreDialog::refresh);
    connect(tabs, &QTabBar::currentChanged, this, &ExploreDialog::refresh);
    connect(scope, &QComboBox::currentTextChanged, this, &ExploreDialog::refresh);
    connect(calendar, &QCalendarWidget::selectionChanged, this, &ExploreDialog::refresh);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(more, &QPushButton::clicked, this, [this] { limit += 500; refresh(); });
    connect(scan, &QPushButton::clicked, this, &ExploreDialog::analyze);
    connect(duplicates, &QPushButton::clicked, this, &ExploreDialog::refresh);
    connect(similar, &QPushButton::clicked, this, [this](bool checked) {
        auto *item = results->currentItem();
        reference = item && checked ? item->data(0, Qt::UserRole+1).toString() : QString();
        if (checked && analyses.value(reference).preview.isNull()) {
            similar->setChecked(false);
            summary->setText(tr("Select an image with a preview to compare."));
            return;
        }
        refresh();
    });
    connect(results, &QTreeWidget::itemSelectionChanged, this, [this] {
        const auto selected = results->selectedItems();
        open->setEnabled(selected.size() == 1);
        apply->setEnabled(!selected.isEmpty());
    });
    connect(apply, &QPushButton::clicked, this, &ExploreDialog::editTags);
    connect(open, &QPushButton::clicked, this, [this] {
        if (auto *item = results->currentItem())
            openRecord(item->data(0, Qt::UserRole).toInt());
    });
    connect(results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        openRecord(item->data(0, Qt::UserRole).toInt());
    });
    reload();
    search->setFocus();
}

void ExploreDialog::reload()
{
    QString error;
    rows = Organizer::read(error);
    QSignalBlocker block(scope);
    const auto previous = scope->currentData();
    scope->clear();
    scope->addItem(tr("All collections"), 0);
    QSet<QString> names;
    QSet<int> collections;
    for (const auto &row : std::as_const(rows)) {
        if (!collections.contains(row.collection)) {
            collections.insert(row.collection);
            scope->addItem(row.name, row.collection);
        }
        for (const auto &part : row.tags.split(',', Qt::SkipEmptyParts))
            names.insert(part.trimmed());
    }
    scope->setCurrentIndex(qMax(0, scope->findData(previous)));
    QStringList sorted = names.values();
    sorted.sort(Qt::CaseInsensitive);
    tags->setStringList(sorted);
    refresh();
    if (!error.isEmpty())
        summary->setText(error);
}

void ExploreDialog::refresh()
{
    const int mode = tabs->currentIndex();
    const bool dates = mode == Calendar || mode == Timeline;
    calendar->setVisible(mode == Calendar);
    board->setVisible(mode == Board);
    results->setVisible(mode != Board);
    fileTools->setVisible(mode == Files);
    for (QWidget *widget : QList<QWidget *>{operation, tag, apply, undoTags, open})
        widget->setVisible(mode != Board);
    open->setEnabled(false);
    apply->setEnabled(false);
    more->hide();
    results->clear();
    QList<int> matches;
    const int cid = scope->currentData().toInt();
    const QString text = search->text().trimmed();
    if (mode == Calendar)
        calendar->setDateTextFormat(QDate(), {});
    QTextCharFormat marker;
    marker.setFontWeight(QFont::Bold);
    marker.setForeground(palette().highlight());
    marker.setFontUnderline(true);
    for (int i : Organizer::matching(rows, text)) {
        const auto &row = rows.at(i);
        if (cid && row.collection != cid)
            continue;
        if (dates && !row.date.isValid())
            continue;
        if (mode == Calendar) {
            calendar->setDateTextFormat(row.date, marker);
            if (row.date != calendar->selectedDate())
                continue;
        }
        if (mode != Board || row.groupColumn)
            matches << i;
    }
    if (mode == Board) {
        showBoard(matches);
        return;
    }
    if (dates)
        std::stable_sort(matches.begin(), matches.end(), [this](int a, int b) { return rows.at(a).date < rows.at(b).date; });

    QStringList headers = {tr("Record"), tr("Collection"), tr("Tags"), tr("Status")};
    if (dates)
        headers = QStringList{tr("Date"), tr("Record"), tr("Field"), tr("Collection")};
    if (mode == Files)
        headers = QStringList{tr("File"), tr("Record"), tr("Details"), tr("Copies")};
    results->setHeaderLabels(headers);
    results->header()->setStretchLastSection(false);
    for (int i = 0; i < 4; ++i)
        results->header()->setSectionResizeMode(i, (dates ? i == 1 : i == 0) ? QHeaderView::Stretch : QHeaderView::Interactive);
    if (dates)
        results->setColumnWidth(0, 116);
    else
        results->setColumnWidth(1, 180);
    results->setColumnWidth(2, mode == Files ? 255 : mode == Calendar ? 100 : 155);
    results->setColumnWidth(3, mode == Files ? 78 : 130);
    int total = 0;
    for (int i : matches) {
        const auto &row = rows.at(i);
        if (mode == Files) {
            for (auto f = row.files.cbegin(); f != row.files.cend(); ++f) {
                const auto data = analyses.value(f.key());
                const auto count = copies.value(data.digest);
                if ((duplicates->isChecked() && count < 2) ||
                        (similar->isChecked() && !analyses.value(reference).similar(data)))
                    continue;
                if (filterColor.isValid()) {
                    const auto &image = data.colorSample;
                    int near = 0;
                    for (int y = 0; y < image.height(); ++y)
                        for (int x = 0; x < image.width(); ++x) {
                            const auto pixel = image.pixelColor(x,y);
                            if (pixel.alpha() >= 128 && qAbs(pixel.red()-filterColor.red())
                                + qAbs(pixel.green()-filterColor.green()) + qAbs(pixel.blue()-filterColor.blue()) <= 100)
                                ++near;
                        }
                    if (near < 4) continue;
                }
                if (++total > limit)
                    continue;
                auto *item = new QTreeWidgetItem(results, {f.value(), row.title, data.description,
                                                           count ? QString::number(count) : QString()});
                item->setData(0, Qt::UserRole, i);
                item->setData(0, Qt::UserRole+1, f.key());
                item->setToolTip(1, row.name);
                if (!data.preview.isNull())
                    item->setIcon(0, QPixmap::fromImage(data.preview));
            }
        } else if (++total <= limit) {
            auto *item = new QTreeWidgetItem(results, dates ?
                    QStringList{row.date.toString(Qt::ISODate), row.title, row.dateName, row.name} :
                    QStringList{row.title, row.name, row.tags, row.group});
            item->setData(0, Qt::UserRole, i);
            item->setToolTip(3, dates ? row.name : row.groupName);
        }
    }
    more->setVisible(total > limit);
    summary->setText(tr("%1 of %2 matches").arg(results->topLevelItemCount()).arg(total));
    if (dates && !total)
        summary->setText(mode == Calendar ? tr("No records on this day. Underlined dates have records.") :
                         tr("Add a date to a record to see it here."));
    if (mode == Files && analyses.isEmpty())
        summary->setText(tr("%1 files  ·  Analyze to compare all workspace attachments locally.").arg(total));
    duplicates->setEnabled(!analyses.isEmpty());
    similar->setEnabled(!analyses.isEmpty());
}

void ExploreDialog::showBoard(const QList<int> &matches)
{
    auto *panel = new QWidget;
    auto *layout = new QHBoxLayout(panel);
    QMap<QString, QListWidget *> lanes;
    for (int i : matches) {
        const auto &row = rows.at(i);
        QStringList labels = row.choices.values();
        const auto current = row.group.isEmpty() ? tr("Unassigned") : row.group;
        if (!labels.contains(current))
            labels << current;
        for (const auto &label : labels) {
            if (lanes.contains(label))
                continue;
            auto *column = new QVBoxLayout;
            auto *heading = new QLabel(label);
            heading->setTextFormat(Qt::PlainText);
            column->addWidget(heading);
            auto *list = new QListWidget;
            list->setMinimumWidth(205);
            list->setSpacing(4);
            column->addWidget(list, 1);
            auto *move = new QPushButton(tr("Move selected…"));
            move->setAutoDefault(false);
            column->addWidget(move);
            connect(list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
                openRecord(item->data(Qt::UserRole).toInt());
            });
            connect(move, &QPushButton::clicked, this, [this, list] {
                if (!list->currentItem())
                    return;
                const auto row = rows.at(list->currentItem()->data(Qt::UserRole).toInt());
                bool ok;
                const auto choice = QInputDialog::getItem(this, row.title, row.groupName, row.choices.values(), 0, false, &ok);
                if (ok)
                    saved(Organizer::move(row, row.choices.key(choice)));
            });
            layout->addLayout(column);
            lanes.insert(label, list);
        }
        auto *item = new QListWidgetItem(row.title + "\n" + row.name + "  ·  " + row.groupName, lanes[current]);
        item->setData(Qt::UserRole, i);
    }
    if (auto *old = board->takeWidget())
        old->deleteLater();
    board->setWidget(panel);
    summary->setText(matches.isEmpty() ? tr("Add a single-choice field such as Status to use the board.") :
                     tr("%1 cards  ·  Double-click to open a record.").arg(matches.size()));
}

void ExploreDialog::openRecord(int index)
{
    collection = rows.at(index).collection;
    record = rows.at(index).id;
    accept();
}

void ExploreDialog::saved(const QString &error)
{
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Could not save"), error);
        return;
    }
    changed = true;
    reload();
}

void ExploreDialog::editTags()
{
    QList<Organizer::Record> selected;
    QSet<int> seen;
    for (auto *item : results->selectedItems()) {
        const int index = item->data(0, Qt::UserRole).toInt();
        if (!seen.contains(index))
            selected << rows.at(index);
        seen.insert(index);
    }
    const auto name = tag->text().trimmed();
    if (name.isEmpty() || selected.isEmpty())
        return;
    const int action = operation->currentIndex();
    QString add = action == 0 ? name : QString();
    if (action == 2) {
        add = QInputDialog::getText(this, tr("Rename tag"), tr("New name")).trimmed();
        if (add.isEmpty())
            return;
    }
    if (selected.size() > 1 && QMessageBox::question(this, tr("Update tags"),
            tr("Apply to %1 selected records?").arg(selected.size()),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    saved(Organizer::editTags(selected, action ? name : QString(), add, &previousTags));
    undoTags->setEnabled(!previousTags.isEmpty());
}

void ExploreDialog::analyze()
{
    QSet<QString> paths;
    for (const auto &row : std::as_const(rows))
        for (auto it = row.files.cbegin(); it != row.files.cend(); ++it)
            paths.insert(it.key());
    if (paths.isEmpty())
        return;
    scan->setEnabled(false);
    scan->setText(tr("Analyzing…"));
    const auto files = paths.values();
    auto *watch = new QFutureWatcher<Organizer::Analysis>(this);
    connect(this, &QDialog::finished, watch, &QFutureWatcherBase::cancel);
    connect(watch, &QFutureWatcherBase::finished, this, [this, watch, files] {
        if (watch->isCanceled())
            return;
        analyses.clear();
        copies.clear();
        for (int i = 0; i < files.size(); ++i) {
            auto data = watch->resultAt(i);
            if (!data.preview.isNull())
                data.colorSample = data.preview.scaled(8,8,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
            analyses.insert(files.at(i), data);
            if (!data.digest.isEmpty())
                ++copies[data.digest];
        }
        watch->deleteLater();
        scan->setEnabled(true);
        scan->setText(tr("Rescan"));
        refresh();
    });
    watch->setFuture(QtConcurrent::mapped(files, &Organizer::inspect));
}

void ExploreDialog::suggest()
{
#ifdef Q_OS_MACOS
    auto *item = results->currentItem();
    const auto image = item ? analyses.value(item->data(0, Qt::UserRole+1).toString()).preview : QImage();
    if (image.isNull() || results->selectedItems().size() != 1) {
        summary->setText(tr("Analyze files and select one image with a preview first."));
        return;
    }
    QString error;
    const auto labels = Organizer::classify(image, error);
    if (labels.isEmpty()) {
        summary->setText(error.isEmpty() ? tr("No confident suggestions for this image.") : error);
        return;
    }
    bool ok;
    const auto label = QInputDialog::getItem(this, tr("Local suggestions"), tr("Choose a tag to review"), labels, 0, false, &ok);
    if (ok) {
        operation->setCurrentIndex(0);
        tag->setText(label);
        tag->setFocus();
    }
#endif
}
