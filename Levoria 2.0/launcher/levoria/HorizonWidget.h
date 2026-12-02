// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>
#include <functional>

class QLabel;
class QNetworkAccessManager;
class QPushButton;
class QTimer;
class QUrl;
class QResizeEvent;

namespace Levoria {

class HorizonEmbedSurface;

/** Embeds the unmodified official Horizon launcher on X11.
 *
 * Horizon remains a separate process and owns its settings, instances, accounts,
 * game processes and updater. This widget only discovers and reparents its X11
 * top-level window. It never takes Qt ownership of the foreign window.
 */
class HorizonWidget final : public QWidget {
public:
    explicit HorizonWidget(QWidget* parent = nullptr);
    ~HorizonWidget() override;

    void activate();

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void setState(const QString& title, const QString& detail, bool retry = false);
    QString executable() const;
    void ensureInstalled();
    void installOfficialLauncher();
    void requestBytes(const QUrl& url, const std::function<void(const QByteArray&, const QString&)>& done,
                      bool showProgress = false);
    void startLauncher();
    void scanForWindow();
    void scheduleRestartDiscovery();

    HorizonEmbedSurface* m_surface = nullptr;
    QWidget* m_overlay = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_detail = nullptr;
    QPushButton* m_retry = nullptr;
    QNetworkAccessManager* m_network = nullptr;
    QTimer* m_scanTimer = nullptr;
    QString m_launchedExecutable;
    qint64 m_launchedPid = 0;
    int m_restartSearches = 0;
    bool m_installing = false;
    bool m_started = false;
    bool m_closing = false;
};

} // namespace Levoria
