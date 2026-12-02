// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonWidget.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QShowEvent>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

#if defined(Q_OS_LINUX)
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#elif defined(Q_OS_WIN)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

Q_LOGGING_CATEGORY(logHorizonEmbed, "levoria.horizon.embed")

namespace Levoria {
namespace {

constexpr int HorizonTitlebarCrop = 32;

QString releaseAssetName()
{
#if defined(Q_OS_LINUX)
    return QSysInfo::currentCpuArchitecture() == "x86_64"
        ? QStringLiteral("horizon-launcher-linux-x86_64.tar.gz") : QString();
#elif defined(Q_OS_WIN)
    return QSysInfo::currentCpuArchitecture() == "x86_64"
        ? QStringLiteral("horizon-launcher-windows-x64.zip") : QString();
#else
    return {};
#endif
}

QString extractLauncher(const QByteArray& bytes, const QString& root, QString& executablePath)
{
    std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
    archive_read_support_filter_all(reader.get());
    archive_read_support_format_all(reader.get());
    if (archive_read_open_memory(reader.get(), bytes.constData(), bytes.size()) != ARCHIVE_OK)
        return QString::fromUtf8(archive_error_string(reader.get()));

    archive_entry* entry = nullptr;
    while (archive_read_next_header(reader.get(), &entry) == ARCHIVE_OK) {
        const auto relative = QDir::cleanPath(QString::fromUtf8(archive_entry_pathname(entry)));
        if (relative == "." || relative == ".." || relative.startsWith("../") ||
            QDir::isAbsolutePath(relative) || relative.contains(':'))
            return QStringLiteral("Unsafe path in Horizon archive.");
        const auto path = QDir(root).filePath(relative);
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            if (!QDir().mkpath(path)) return QStringLiteral("Could not create Horizon directory.");
            continue;
        }
        if (archive_entry_filetype(entry) != AE_IFREG) {
            archive_read_data_skip(reader.get());
            continue;
        }
        if (!QDir().mkpath(QFileInfo(path).absolutePath()))
            return QStringLiteral("Could not create Horizon directory.");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return file.errorString();
        char buffer[65536];
        la_ssize_t count = 0;
        while ((count = archive_read_data(reader.get(), buffer, sizeof buffer)) > 0) {
            if (file.write(buffer, count) != count) return file.errorString();
        }
        if (count < 0) return QString::fromUtf8(archive_error_string(reader.get()));
        file.close();
        if (QFileInfo(path).fileName() == "horizon-launcher" || QFileInfo(path).fileName() == "horizon-launcher.exe") {
            QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeUser |
                                  QFile::ExeGroup | QFile::ExeOther);
            executablePath = path;
        }
    }
    return executablePath.isEmpty() ? QStringLiteral("The archive contains no Horizon launcher.") : QString();
}

#if defined(Q_OS_LINUX)
QList<Window> clientWindows(Display* display)
{
    QList<Window> result;
    const Atom listAtom = XInternAtom(display, "_NET_CLIENT_LIST", True);
    if (listAtom == None) return result;
    Atom type = None;
    int format = 0;
    unsigned long count = 0, remaining = 0;
    unsigned char* bytes = nullptr;
    if (XGetWindowProperty(display, DefaultRootWindow(display), listAtom, 0, 4096, False, XA_WINDOW,
                           &type, &format, &count, &remaining, &bytes) != Success || !bytes)
        return result;
    auto* windows = reinterpret_cast<Window*>(bytes);
    for (unsigned long i = 0; i < count; ++i) result.append(windows[i]);
    XFree(bytes);
    return result;
}

qint64 windowPid(Display* display, Window window)
{
    const Atom pidAtom = XInternAtom(display, "_NET_WM_PID", True);
    if (pidAtom == None) return 0;
    Atom type = None;
    int format = 0;
    unsigned long count = 0, remaining = 0;
    unsigned char* bytes = nullptr;
    if (XGetWindowProperty(display, window, pidAtom, 0, 1, False, XA_CARDINAL,
                           &type, &format, &count, &remaining, &bytes) != Success || !bytes)
        return 0;
    const auto pid = count ? static_cast<qint64>(*reinterpret_cast<unsigned long*>(bytes)) : 0;
    XFree(bytes);
    return pid;
}

bool isHorizonWindow(Display* display, Window window)
{
    XClassHint hint{};
    if (!XGetClassHint(display, window, &hint)) return false;
    const auto instance = QString::fromLocal8Bit(hint.res_name ? hint.res_name : "");
    const auto klass = QString::fromLocal8Bit(hint.res_class ? hint.res_class : "");
    if (hint.res_name) XFree(hint.res_name);
    if (hint.res_class) XFree(hint.res_class);
    return instance == "horizon-launcher" && klass.compare("horizon-launcher", Qt::CaseInsensitive) == 0;
}

bool processLooksLikeHorizon(qint64 pid)
{
    if (pid <= 0) return false;
    const auto executable = QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget();
    return QFileInfo(executable).fileName() == "horizon-launcher";
}
#elif defined(Q_OS_WIN)
bool processLooksLikeHorizon(qint64 pid)
{
    if (pid <= 0) return false;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!process) return false;
    wchar_t path[32768]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    const bool queried = QueryFullProcessImageNameW(process, 0, path, &size) != FALSE;
    CloseHandle(process);
    return queried && QFileInfo(QString::fromWCharArray(path, static_cast<qsizetype>(size))).fileName().compare("horizon-launcher.exe", Qt::CaseInsensitive) == 0;
}

struct WinWindowSearch {
    qint64 preferredPid = 0;
    HWND found = nullptr;
    qint64 pid = 0;
};

BOOL CALLBACK findHorizonWindow(HWND window, LPARAM parameter)
{
    auto* search = reinterpret_cast<WinWindowSearch*>(parameter);
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (!pid || (pid != search->preferredPid && !processLooksLikeHorizon(pid))) return TRUE;
    search->found = window;
    search->pid = pid;
    return FALSE;
}
#endif

} // namespace

class HorizonEmbedSurface final : public QWidget {
public:
    explicit HorizonEmbedSurface(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_NativeWindow);
        setFocusPolicy(Qt::StrongFocus);
        setObjectName("horizonEmbedSurface");
#if defined(Q_OS_LINUX)
        m_display = XOpenDisplay(nullptr);
#endif
    }

    ~HorizonEmbedSurface() override { detach();
#if defined(Q_OS_LINUX)
        if (m_display) XCloseDisplay(m_display);
#endif
    }

    bool available() const
    {
#if defined(Q_OS_LINUX)
        return m_display != nullptr;
#elif defined(Q_OS_WIN)
        return true;
#else
        return false;
#endif
    }

    bool attached() const { return m_window != 0; }
    quintptr windowId() const { return m_window; }

    bool attach(quintptr id)
    {
#if defined(Q_OS_LINUX)
        if (!m_display || !id) return false;
        detach();
        m_window = static_cast<Window>(id);
        XWindowAttributes attributes{};
        if (!XGetWindowAttributes(m_display, m_window, &attributes)) { m_window = 0; return false; }
        XUnmapWindow(m_display, m_window);
        XReparentWindow(m_display, m_window, static_cast<Window>(winId()), 0, -HorizonTitlebarCrop);
        resizeForeign();
        XMapWindow(m_display, m_window);
        XFlush(m_display);
        setProperty("horizonAttached", true);
        qCInfo(logHorizonEmbed) << "Embedded Horizon X11 window" << Qt::hex << id;
        return true;
#elif defined(Q_OS_WIN)
        if (!id) return false;
        detach();
        const auto window = reinterpret_cast<HWND>(id);
        if (!IsWindow(window)) return false;
        m_window = id;
        m_originalParent = GetParent(window);
        m_originalStyle = GetWindowLongPtrW(window, GWL_STYLE);
        m_originalExStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
        GetWindowRect(window, &m_originalRect);
        SetWindowLongPtrW(window, GWL_STYLE,
                          (m_originalStyle | WS_CHILD) & ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME |
                                                          WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU));
        SetWindowLongPtrW(window, GWL_EXSTYLE, m_originalExStyle & ~(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE));
        SetLastError(0);
        const auto previous = SetParent(window, reinterpret_cast<HWND>(winId()));
        if (!previous && GetLastError() != 0) { m_window = 0; return false; }
        resizeForeign();
        ShowWindow(window, SW_SHOW);
        setProperty("horizonAttached", true);
        qCInfo(logHorizonEmbed) << "Embedded Horizon Win32 window" << Qt::hex << id;
        return true;
#else
        Q_UNUSED(id)
        return false;
#endif
    }

    void detach()
    {
#if defined(Q_OS_LINUX)
        if (!m_display || !m_window) return;
        if (stillExists()) {
            const QPoint position = mapToGlobal(QPoint(30, 30));
            XUnmapWindow(m_display, m_window);
            XReparentWindow(m_display, m_window, DefaultRootWindow(m_display), position.x(), position.y());
            XResizeWindow(m_display, m_window, qMax(960, width()), qMax(600, height() + HorizonTitlebarCrop));
            XMapWindow(m_display, m_window);
            XFlush(m_display);
            qCInfo(logHorizonEmbed) << "Detached Horizon X11 window" << Qt::hex << m_window;
        }
#elif defined(Q_OS_WIN)
        if (m_window) {
            const auto window = reinterpret_cast<HWND>(m_window);
            if (IsWindow(window)) {
                SetParent(window, m_originalParent);
                SetWindowLongPtrW(window, GWL_STYLE, m_originalStyle);
                SetWindowLongPtrW(window, GWL_EXSTYLE, m_originalExStyle);
                SetWindowPos(window, nullptr, m_originalRect.left, m_originalRect.top,
                             qMax<LONG>(960, m_originalRect.right - m_originalRect.left),
                             qMax<LONG>(600, m_originalRect.bottom - m_originalRect.top),
                             SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
                qCInfo(logHorizonEmbed) << "Detached Horizon Win32 window" << Qt::hex << m_window;
            }
        }
#endif
        m_window = 0;
        setProperty("horizonAttached", false);
    }

    bool stillExists() const
    {
#if defined(Q_OS_LINUX)
        if (!m_display || !m_window) return false;
        Window root = 0, parent = 0;
        Window* children = nullptr;
        unsigned int count = 0;
        if (!XQueryTree(m_display, static_cast<Window>(winId()), &root, &parent, &children, &count)) return false;
        bool found = false;
        for (unsigned int i = 0; i < count; ++i) found = found || children[i] == m_window;
        if (children) XFree(children);
        return found;
#elif defined(Q_OS_WIN)
        return m_window && IsWindow(reinterpret_cast<HWND>(m_window));
#else
        return false;
#endif
    }

protected:
    void resizeEvent(QResizeEvent* event) override { QWidget::resizeEvent(event); resizeForeign(); }
    void focusInEvent(QFocusEvent* event) override
    {
        QWidget::focusInEvent(event);
#if defined(Q_OS_LINUX)
        if (m_display && m_window) { XSetInputFocus(m_display, m_window, RevertToParent, CurrentTime); XFlush(m_display); }
#elif defined(Q_OS_WIN)
        if (m_window) SetFocus(reinterpret_cast<HWND>(m_window));
#endif
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        setFocus(Qt::MouseFocusReason);
        QWidget::mousePressEvent(event);
    }

private:
    void resizeForeign()
    {
#if defined(Q_OS_LINUX)
        if (m_display && m_window && width() > 0 && height() > 0) {
            XMoveResizeWindow(m_display, m_window, 0, -HorizonTitlebarCrop,
                              static_cast<unsigned int>(width()), static_cast<unsigned int>(height() + HorizonTitlebarCrop));
            XFlush(m_display);
        }
#elif defined(Q_OS_WIN)
        if (m_window && width() > 0 && height() > 0) {
            MoveWindow(reinterpret_cast<HWND>(m_window), 0, -HorizonTitlebarCrop,
                       width(), height() + HorizonTitlebarCrop, TRUE);
        }
#endif
    }

#if defined(Q_OS_LINUX)
    Display* m_display = nullptr;
#elif defined(Q_OS_WIN)
    HWND m_originalParent = nullptr;
    LONG_PTR m_originalStyle = 0;
    LONG_PTR m_originalExStyle = 0;
    RECT m_originalRect{};
#endif
    quintptr m_window = 0;
};

HorizonWidget::HorizonWidget(QWidget* parent) : QWidget(parent)
{
    setObjectName("horizonPage");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_surface = new HorizonEmbedSurface(this);
    layout->addWidget(m_surface, 1);

    m_overlay = new QWidget(m_surface);
    m_overlay->setObjectName("horizonEmbedOverlay");
    m_overlay->setStyleSheet("#horizonEmbedOverlay { background: #100b27; }"
                             "#horizonEmbedOverlay QLabel { color: #eee9ff; }"
                             "#horizonEmbedOverlay QPushButton { background: #6f4ce8; color: white; border: 0; border-radius: 5px; padding: 9px 18px; }");
    auto* overlayLayout = new QVBoxLayout(m_overlay);
    overlayLayout->setContentsMargins(40, 40, 40, 40);
    overlayLayout->addStretch();
    auto* logo = new QLabel;
    logo->setAlignment(Qt::AlignCenter);
    logo->setPixmap(QPixmap(":/horizon/icon.png").scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    overlayLayout->addWidget(logo);
    m_title = new QLabel(tr("Starting Horizon…"));
    m_title->setAlignment(Qt::AlignCenter);
    m_title->setStyleSheet("font-size: 24px; font-weight: 700;");
    overlayLayout->addWidget(m_title);
    m_detail = new QLabel;
    m_detail->setAlignment(Qt::AlignCenter);
    m_detail->setWordWrap(true);
    overlayLayout->addWidget(m_detail);
    auto* retryRow = new QHBoxLayout;
    retryRow->addStretch();
    m_retry = new QPushButton(tr("Try again"));
    retryRow->addWidget(m_retry);
    retryRow->addStretch();
    overlayLayout->addLayout(retryRow);
    overlayLayout->addStretch();
    m_retry->hide();

    m_network = new QNetworkAccessManager(this);
    m_scanTimer = new QTimer(this);
    m_scanTimer->setInterval(250);
    connect(m_scanTimer, &QTimer::timeout, this, [this] { scanForWindow(); });
    connect(m_retry, &QPushButton::clicked, this, [this] {
        m_started = false;
        m_restartSearches = 0;
        activate();
    });
    connect(m_surface, &QObject::destroyed, this, [this] { m_surface = nullptr; });
    setState(tr("Horizon"), tr("Open this page on an X11 desktop to start the official launcher."));
}

HorizonWidget::~HorizonWidget()
{
    m_closing = true;
    m_scanTimer->stop();
    if (m_surface) m_surface->detach();
    // Horizon is deliberately left running. It owns its updater and game processes.
}

void HorizonWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_overlay->setGeometry(m_surface->rect());
    activate();
}

void HorizonWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_overlay && m_surface) m_overlay->setGeometry(m_surface->rect());
}

void HorizonWidget::activate()
{
    m_overlay->setGeometry(m_surface->rect());
    if (m_surface->attached()) { m_overlay->hide(); return; }
    const auto platform = QGuiApplication::platformName().toLower();
    const bool supported = platform == "xcb" || platform == "windows";
    if (!supported) {
        setState(tr("Horizon embedding requires X11"),
                 platform.contains("wayland")
                     ? tr("This session is using Wayland. External native windows cannot be safely embedded here. Log into an X11 session to use Horizon inside Levoria.")
                     : tr("The active Qt platform (%1) does not support native external-window embedding.").arg(platform));
        return;
    }
    if (!m_surface->available()) {
        setState(tr("Could not connect to X11"), tr("Levoria could not open the current X11 display."), true);
        return;
    }
    if (!m_started) ensureInstalled();
    else if (!m_scanTimer->isActive()) m_scanTimer->start();
}

void HorizonWidget::setState(const QString& title, const QString& detail, bool retry)
{
    m_overlay->setGeometry(m_surface->rect());
    m_title->setText(title);
    m_detail->setText(detail);
    m_retry->setVisible(retry);
    m_overlay->show();
    m_overlay->raise();
}

QString HorizonWidget::executable() const
{
    const auto managed = QSettings().value("HorizonOfficialLauncherPath").toString();
    if (!managed.isEmpty() && QFileInfo(managed).isExecutable()) return managed;
    const auto legacy = QSettings().value("HorizonManagedPath").toString();
    if (!legacy.isEmpty() && QFileInfo(legacy).isExecutable()) return legacy;
    return QStandardPaths::findExecutable("horizon-launcher");
}

void HorizonWidget::ensureInstalled()
{
    if (!executable().isEmpty()) {
        scanForWindow();
        if (!m_surface->attached()) startLauncher();
        return;
    }
    installOfficialLauncher();
}

void HorizonWidget::requestBytes(const QUrl& url,
                                 const std::function<void(const QByteArray&, const QString&)>& done,
                                 bool showProgress)
{
    if (url.scheme() != "https" || (url.host() != "api.github.com" && url.host() != "github.com" &&
                                    !url.host().endsWith("githubusercontent.com"))) {
        done({}, tr("Unexpected download address."));
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "Levoria/2.0 Horizon embed installer");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto* reply = m_network->get(request);
    if (showProgress) connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64 total) {
        if (received > 400LL * 1024 * 1024) { reply->abort(); return; }
        if (total > 0) setState(tr("Installing Horizon…"), tr("Downloading the official launcher: %1%").arg(received * 100 / total));
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        const auto error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        const auto bytes = error.isEmpty() ? reply->readAll() : QByteArray();
        reply->deleteLater();
        done(bytes, error);
    });
}

void HorizonWidget::installOfficialLauncher()
{
    if (m_installing) return;
    const auto assetName = releaseAssetName();
    if (assetName.isEmpty()) {
        setState(tr("Horizon is unavailable for this system"),
                 tr("The official launcher currently provides supported Linux x86-64 and Windows x64 builds."));
        return;
    }
    m_installing = true;
    setState(tr("Installing Horizon…"), tr("Finding the current official launcher release."));
    requestBytes(QUrl("https://api.github.com/repos/horizon-rust/horizon/git/matching-refs/tags/launcher@"),
                 [this, assetName](const QByteArray& refs, const QString& error) {
        if (!error.isEmpty()) { m_installing = false; setState(tr("Could not install Horizon"), error, true); return; }
        QString tag;
        QVersionNumber newest;
        for (const auto& value : QJsonDocument::fromJson(refs).array()) {
            const auto ref = value.toObject().value("ref").toString();
            if (!ref.startsWith("refs/tags/launcher@")) continue;
            const auto candidate = ref.mid(QStringLiteral("refs/tags/").size());
            const auto version = QVersionNumber::fromString(candidate.mid(QStringLiteral("launcher@").size()));
            if (!version.isNull() && (tag.isEmpty() || QVersionNumber::compare(version, newest) > 0)) {
                tag = candidate;
                newest = version;
            }
        }
        if (tag.isEmpty()) { m_installing = false; setState(tr("Could not install Horizon"), tr("No official launcher release was found."), true); return; }
        const auto endpoint = QUrl("https://api.github.com/repos/horizon-rust/horizon/releases/tags/" +
                                   QString::fromLatin1(QUrl::toPercentEncoding(tag)));
        requestBytes(endpoint, [this, tag, assetName](const QByteArray& releaseBytes, const QString& releaseError) {
            if (!releaseError.isEmpty()) { m_installing = false; setState(tr("Could not install Horizon"), releaseError, true); return; }
            QJsonObject asset;
            for (const auto& value : QJsonDocument::fromJson(releaseBytes).object().value("assets").toArray()) {
                const auto candidate = value.toObject();
                if (candidate.value("name").toString() == assetName) { asset = candidate; break; }
            }
            const auto url = QUrl(asset.value("browser_download_url").toString());
            const auto digest = asset.value("digest").toString();
            if (url.isEmpty() || !digest.startsWith("sha256:") || digest.size() != 71) {
                m_installing = false;
                setState(tr("Could not install Horizon"), tr("The official release did not provide a verifiable build for this system."), true);
                return;
            }
            requestBytes(url, [this, tag, digest](const QByteArray& archive, const QString& downloadError) {
                if (!downloadError.isEmpty()) { m_installing = false; setState(tr("Could not install Horizon"), downloadError, true); return; }
                const auto actual = QString::fromLatin1(QCryptographicHash::hash(archive, QCryptographicHash::Sha256).toHex());
                if (actual != digest.mid(7).toLower()) {
                    m_installing = false;
                    setState(tr("Could not install Horizon"), tr("The official launcher archive failed SHA-256 verification."), true);
                    return;
                }
                const auto root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/official-horizon";
                if (!QDir().mkpath(root)) { m_installing = false; setState(tr("Could not install Horizon"), tr("The install directory could not be created."), true); return; }
                auto stage = std::make_unique<QTemporaryDir>(root + "/.install-XXXXXX");
                if (!stage->isValid()) { m_installing = false; setState(tr("Could not install Horizon"), tr("The download could not be staged."), true); return; }
                QString binary;
                const auto unpackError = extractLauncher(archive, stage->path(), binary);
                if (!unpackError.isEmpty()) { m_installing = false; setState(tr("Could not install Horizon"), unpackError, true); return; }
                const auto target = QDir(root).filePath(tag);
                if (QDir(target).exists() && !QDir(target).removeRecursively()) { m_installing = false; setState(tr("Could not install Horizon"), tr("An incomplete installation could not be replaced."), true); return; }
                const auto relative = QDir(stage->path()).relativeFilePath(binary);
                stage->setAutoRemove(false);
                if (!QDir().rename(stage->path(), target)) { m_installing = false; setState(tr("Could not install Horizon"), tr("The installation could not be completed."), true); return; }
                const auto installed = QDir(target).filePath(relative);
                QSettings settings;
                settings.setValue("HorizonOfficialLauncherPath", installed);
                settings.remove("HorizonManagedPath");
                m_installing = false;
                qCInfo(logHorizonEmbed) << "Installed official Horizon launcher" << tag << installed;
                startLauncher();
            }, true);
        });
    });
}

void HorizonWidget::startLauncher()
{
    if (m_closing) return;
    m_launchedExecutable = executable();
    if (m_launchedExecutable.isEmpty()) { setState(tr("Horizon is missing"), tr("The official launcher executable could not be found."), true); return; }
    m_started = true;
    setState(tr("Starting Horizon…"), tr("Waiting for the official launcher window."));
    qint64 pid = 0;
    if (!QProcess::startDetached(m_launchedExecutable, {}, QFileInfo(m_launchedExecutable).absolutePath(), &pid)) {
        qCWarning(logHorizonEmbed) << "Could not start Horizon" << m_launchedExecutable;
        setState(tr("Horizon could not start"), tr("The official launcher process could not be created."), true);
        return;
    }
    m_launchedPid = pid;
    qCInfo(logHorizonEmbed) << "Started independent Horizon process" << m_launchedPid << m_launchedExecutable;
    m_scanTimer->start();
}

void HorizonWidget::scanForWindow()
{
#if defined(Q_OS_LINUX)
    if (m_closing || QGuiApplication::platformName().toLower() != "xcb") return;
    if (m_surface->attached()) {
        if (m_surface->stillExists()) return;
        qCInfo(logHorizonEmbed) << "Embedded Horizon window disappeared; searching for replacement";
        m_surface->detach();
        setState(tr("Horizon is restarting…"), tr("Waiting for its replacement window."));
        scheduleRestartDiscovery();
    }
    Display* display = XOpenDisplay(nullptr);
    if (!display) return;
    quintptr found = 0;
    qint64 foundPid = 0;
    for (const auto window : clientWindows(display)) {
        if (!isHorizonWindow(display, window)) continue;
        const auto pid = windowPid(display, window);
        if (pid == m_launchedPid || processLooksLikeHorizon(pid)) {
            found = static_cast<quintptr>(window);
            foundPid = pid;
            break;
        }
    }
    XCloseDisplay(display);
    if (!found) return;
    if (m_surface->attach(found)) {
        m_launchedPid = foundPid;
        m_overlay->hide();
        m_scanTimer->setInterval(500);
        if (!m_scanTimer->isActive()) m_scanTimer->start();
        qCInfo(logHorizonEmbed) << "Horizon embedding succeeded for PID" << foundPid;
    } else {
        qCWarning(logHorizonEmbed) << "Horizon X11 reparenting failed" << Qt::hex << found;
        setState(tr("Could not embed Horizon"), tr("Its X11 window was found but could not be attached."), true);
    }
#elif defined(Q_OS_WIN)
    if (m_closing || QGuiApplication::platformName().toLower() != "windows") return;
    if (m_surface->attached()) {
        if (m_surface->stillExists()) return;
        qCInfo(logHorizonEmbed) << "Embedded Horizon window disappeared; searching for replacement";
        m_surface->detach();
        setState(tr("Horizon is restarting…"), tr("Waiting for its replacement window."));
        scheduleRestartDiscovery();
    }
    WinWindowSearch search{m_launchedPid};
    EnumWindows(findHorizonWindow, reinterpret_cast<LPARAM>(&search));
    if (!search.found) return;
    if (m_surface->attach(reinterpret_cast<quintptr>(search.found))) {
        m_launchedPid = search.pid;
        m_overlay->hide();
        m_scanTimer->setInterval(500);
        if (!m_scanTimer->isActive()) m_scanTimer->start();
        qCInfo(logHorizonEmbed) << "Horizon embedding succeeded for PID" << search.pid;
    } else {
        qCWarning(logHorizonEmbed) << "Horizon Win32 parenting failed" << search.found;
        setState(tr("Could not embed Horizon"), tr("Its Windows window was found but could not be attached."), true);
    }
#endif
}

void HorizonWidget::scheduleRestartDiscovery()
{
    m_restartSearches = 0;
    m_scanTimer->setInterval(500);
    if (!m_scanTimer->isActive()) m_scanTimer->start();
    QTimer::singleShot(15000, this, [this] {
        if (m_closing || m_surface->attached()) return;
        m_scanTimer->stop();
        setState(tr("Horizon is closed"), tr("Use Try again to start the official launcher."), true);
    });
}

} // namespace Levoria
