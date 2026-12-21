#include "browsercapturepage.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace {
struct BrowserTarget {
    const char *id;
    const char *label;
    const char *appSupportRel;
    const char *extensionsUrl;
};

constexpr BrowserTarget kBrowsers[] = {
    {"chrome", "Google Chrome", "Google/Chrome", "chrome://extensions"},
    {"brave", "Brave", "BraveSoftware/Brave-Browser", "brave://extensions"},
    {"edge", "Microsoft Edge", "Microsoft Edge", "edge://extensions"},
    {"arc", "Arc", "Arc/User Data", "arc://extensions"},
};

QString shellQuote(QString s)
{
    s.replace("'", "'\\''");
    return "'" + s + "'";
}

QString extractCaptureBundle()
{
    const auto base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (base.isEmpty())
        return {};
    const QString root = base + "/capture";
    const QString extDir = root + "/extension";
    if (!QDir().mkpath(extDir))
        return {};

    const QList<QPair<QString, QString>> files = {
        {":/capture/host.py", root + "/host.py"},
        {":/capture/extension/manifest.json", extDir + "/manifest.json"},
        {":/capture/extension/popup.html", extDir + "/popup.html"},
        {":/capture/extension/popup.js", extDir + "/popup.js"},
        {":/capture/extension/background.js", extDir + "/background.js"},
    };
    for (const auto &pair : files) {
        QFile src(pair.first);
        if (!src.open(QIODevice::ReadOnly))
            return {};
        const QByteArray bytes = src.readAll();
        QSaveFile dst(pair.second);
        if (!dst.open(QIODevice::WriteOnly) || dst.write(bytes) != bytes.size() || !dst.commit())
            return {};
    }
    return root;
}

QString findPython3()
{
    QStringList extra{"/opt/homebrew/bin", "/usr/local/bin", "/usr/bin"};
    const QString py = QStandardPaths::findExecutable("python3");
    return py.isEmpty() ? QStandardPaths::findExecutable("python3", extra) : py;
}

QString manifestPathFor(const BrowserTarget &browser)
{
    return QDir::homePath() + "/Library/Application Support/" + browser.appSupportRel
            + "/NativeMessagingHosts/app.rowseed.capture.json";
}
}

BrowserCapturePage::BrowserCapturePage(const QString &executable, QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(9);
    setMinimumWidth(510);

    auto label = [this, layout](const QString &text) {
        auto *item = new QLabel(text, this);
        item->setWordWrap(true);
        layout->addWidget(item);
        return item;
    };

    auto *heading = label(tr("Browser Capture"));
    auto font = heading->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() + 3);
    heading->setFont(font);

    label(tr("Save web links, page screenshots, and images (via right-click or batch grab) straight into "
             "any open Visual Library in Rowseed."));
    layout->addSpacing(4);

    // Step 1: Reveal bundled extension
    label(tr("<b>1. Load the bundled browser extension</b><br>"
             "Open your browser's Extensions page, enable <b>Developer mode</b>, click <b>Load unpacked</b>, "
             "and choose the extension folder below."));

    auto *step1Row = new QHBoxLayout;
    layout->addLayout(step1Row);
    auto *revealBtn = new QPushButton(tr("Reveal Extension Folder"), this);
    revealBtn->setAutoDefault(false);
    auto *copyExtPathBtn = new QPushButton(tr("Copy Folder Path"), this);
    copyExtPathBtn->setAutoDefault(false);
    step1Row->addWidget(revealBtn);
    step1Row->addWidget(copyExtPathBtn);
    step1Row->addStretch();

    const QString bundleRoot = extractCaptureBundle();
    const QString extFolder = bundleRoot.isEmpty() ? QString() : (bundleRoot + "/extension");

    auto *extPathLabel = label(extFolder.isEmpty()
                                   ? tr("Could not extract the bundled extension into App Support.")
                                   : extFolder);
    extPathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    extPathLabel->setStyleSheet("color: palette(mid); font-size: 11px;");

    connect(revealBtn, &QPushButton::clicked, this, [extFolder] {
        if (!extFolder.isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(extFolder));
    });
    connect(copyExtPathBtn, &QPushButton::clicked, this, [extFolder, copyExtPathBtn] {
        if (!extFolder.isEmpty()) {
            QApplication::clipboard()->setText(extFolder);
            copyExtPathBtn->setText(tr("Copied"));
        }
    });

    layout->addSpacing(4);

    // Step 2: Register native host in one click
    label(tr("<b>2. Connect your browser</b><br>"
             "Copy the 32-letter Extension ID shown on the Extensions page, choose your browser, and click Connect."));

    auto *browserRow = new QHBoxLayout;
    layout->addLayout(browserRow);
    auto *browserCombo = new QComboBox(this);
    for (const auto &b : kBrowsers)
        browserCombo->addItem(tr(b.label), QString::fromLatin1(b.id));
    auto *extIdEdit = new QLineEdit(this);
    extIdEdit->setPlaceholderText(tr("Paste 32-letter Extension ID (a-p)"));
    extIdEdit->setMaxLength(32);
    auto *connectBtn = new QPushButton(tr("Connect Browser"), this);
    connectBtn->setAutoDefault(false);
    connectBtn->setStyleSheet("QPushButton:enabled { background: palette(highlight); color: palette(highlighted-text); }");
    browserRow->addWidget(browserCombo);
    browserRow->addWidget(extIdEdit, 1);
    browserRow->addWidget(connectBtn);

    auto *statusLabel = label(QString());
    statusLabel->setTextFormat(Qt::PlainText);

    auto refreshStatus = [statusLabel] {
        QStringList connected;
        for (const auto &b : kBrowsers) {
            if (QFileInfo::exists(manifestPathFor(b)))
                connected << tr(b.label);
        }
        statusLabel->setText(connected.isEmpty()
                                 ? tr("Not connected to any browser yet.")
                                 : tr("Connected browsers: %1").arg(connected.join(", ")));
    };
    refreshStatus();

    connect(connectBtn, &QPushButton::clicked, this, [=] {
        const QString extId = extIdEdit->text().trimmed();
        static const QRegularExpression idRe(R"(\A[a-p]{32}\z)");
        if (!idRe.match(extId).hasMatch()) {
            statusLabel->setText(tr("Enter the 32-letter Extension ID (letters a–p) from your browser's Extensions page."));
            return;
        }
        if (bundleRoot.isEmpty()) {
            statusLabel->setText(tr("Bundled capture host is unavailable. Check App Support permissions."));
            return;
        }
        const QString py = findPython3();
        if (py.isEmpty()) {
            statusLabel->setText(tr("Python 3 was not found in PATH or /usr/bin."));
            return;
        }
        const auto &browser = kBrowsers[qBound(0, browserCombo->currentIndex(), int(std::size(kBrowsers)) - 1)];
        const QString appSupport = QDir::homePath() + "/Library/Application Support";
        const QString launcherDir = appSupport + "/Rowseed";
        const QString hostsDir = appSupport + "/" + browser.appSupportRel + "/NativeMessagingHosts";
        if (!QDir().mkpath(launcherDir) || !QDir().mkpath(hostsDir)) {
            statusLabel->setText(tr("Could not create NativeMessagingHosts directory."));
            return;
        }
        const QString launcherPath = launcherDir + "/capture-" + browser.id;
        QSaveFile launcher(launcherPath);
        const QString script = QString("#!/bin/sh\nexec %1 -I %2 %3\n")
                                   .arg(shellQuote(py),
                                        shellQuote(bundleRoot + "/host.py"),
                                        shellQuote(executable));
        if (!launcher.open(QIODevice::WriteOnly) || launcher.write(script.toUtf8()) == -1 || !launcher.commit()) {
            statusLabel->setText(tr("Could not write native messaging launcher."));
            return;
        }
        QFile::setPermissions(launcherPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        const QJsonObject manifest{
            {"name", "app.rowseed.capture"},
            {"description", "Save web links, screenshots, and images to Rowseed"},
            {"path", launcherPath},
            {"type", "stdio"},
            {"allowed_origins", QJsonArray{"chrome-extension://" + extId + "/"}},
        };
        QSaveFile mf(manifestPathFor(browser));
        const QByteArray body = QJsonDocument(manifest).toJson(QJsonDocument::Indented);
        if (!mf.open(QIODevice::WriteOnly) || mf.write(body) != body.size() || !mf.commit()) {
            statusLabel->setText(tr("Could not write browser native messaging manifest."));
            return;
        }
        statusLabel->setText(tr("Connected to %1! Create a Visual Library if needed, close Preferences, "
                                "and click the Save to Rowseed toolbar icon or right-click any image.")
                                 .arg(tr(browser.label)));
    });

    layout->addSpacing(4);
    label(tr("<b>3. Start capturing</b><br>"
             "Keep Rowseed open with a <b>Visual Library</b> collection. Click the extension icon to save a link, "
             "capture a screenshot, or grab images from the page—or right-click any image and choose "
             "<b>Save image to Rowseed</b>."));
    layout->addStretch();
}
