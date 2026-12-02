// SPDX-License-Identifier: GPL-3.0-only
#include "ModrinthPage.h"
#include "ModrinthAccount.h"
#include "SharedInstanceService.h"
#include "Application.h"
#include "InstanceList.h"
#include "BaseInstance.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QFile>
#include <QInputDialog>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QTabWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace Levoria {
ModrinthPage::ModrinthPage(QWidget* parent) : QWidget(parent), m_cancelled(std::make_shared<std::atomic_bool>(false))
{
    setObjectName("modrinthPage"); auto* layout = new QVBoxLayout(this); layout->setContentsMargins(24, 20, 24, 16);
    auto* heading = new QLabel(tr("Friends")); heading->setObjectName("libraryTitle"); heading->setMinimumHeight(50); heading->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed); layout->addWidget(heading);
    auto* accountRow = new QHBoxLayout; m_identity = new QLabel(tr("Sign in to see your friends.")); m_identity->setTextFormat(Qt::PlainText); accountRow->addWidget(m_identity, 1);
    m_login = new QPushButton(tr("Sign in")); m_logout = new QPushButton(tr("Sign out")); auto* cancel = new QPushButton(tr("Cancel sign-in"));
    accountRow->addWidget(m_login); accountRow->addWidget(cancel); accountRow->addWidget(m_logout); layout->addLayout(accountRow);
    auto* tabs = new QTabWidget; m_tabs = tabs; tabs->tabBar()->hide(); layout->addWidget(tabs, 1);
    auto* friends = new QWidget; auto* friendLayout = new QVBoxLayout(friends); tabs->addTab(friends, tr("Friends"));
    m_friends = new QTreeWidget; m_friends->setHeaderLabels({tr("Friend"), tr("Status")}); m_friends->setRootIsDecorated(false); m_friends->setAlternatingRowColors(true); m_friends->setStyleSheet("QTreeWidget::item { min-height: 34px; }"); m_friends->header()->setSectionResizeMode(0, QHeaderView::Stretch); m_friends->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents); friendLayout->addWidget(m_friends, 1);
    auto* friendActions = new QHBoxLayout; friendLayout->addLayout(friendActions);
    auto action = [this](QString label, QHBoxLayout* row, std::function<void()> callback) {
        auto* button = new QPushButton(label); row->addWidget(button); m_actions.append(button); connect(button, &QPushButton::clicked, this, callback); return button;
    };
    action(tr("Refresh"), friendActions, [this] { refreshFriends(); });
    action(tr("Add friend"), friendActions, [this] {
        bool ok; const QString username = QInputDialog::getText(this, tr("Add friend"), tr("Modrinth username or user ID"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || !ModrinthAccount::safeId(username)) return;
        m_account->request("/v2/user/" + username, [this](QJsonValue user, QString e) {
            if (!e.isEmpty()) { error(e); return; } const QString id = user.toObject().value("id").toString();
            if (!ModrinthAccount::safeId(id)) { error(tr("User not found.")); return; }
            m_account->request("/v3/friend/" + id, [this](QJsonValue, QString e) { if (!e.isEmpty()) error(e); else { error(tr("Friend request sent.")); refreshFriends(); } }, "POST");
        });
    });
    action(tr("Accept request"), friendActions, [this] {
        auto* item = m_friends->currentItem(); if (!item || item->data(0, Qt::UserRole + 1).toString() != "incoming") return;
        m_account->request("/v3/friend/" + item->data(0, Qt::UserRole).toString(), [this](QJsonValue, QString e) { if (!e.isEmpty()) error(e); else refreshFriends(); }, "POST");
    });
    action(tr("Remove / decline"), friendActions, [this] {
        auto* item = m_friends->currentItem(); if (!item) return;
        if (QMessageBox::question(this, tr("Remove friend"), tr("Remove or decline %1?").arg(item->text(0))) != QMessageBox::Yes) return;
        m_account->request("/v3/friend/" + item->data(0, Qt::UserRole).toString(), [this](QJsonValue, QString e) { if (!e.isEmpty()) error(e); else refreshFriends(); }, "DELETE");
    });
    friendActions->addStretch();
    // Shared instances are no longer part of Levoria's navigation. Keep the service-owned
    // widgets parented for compatibility with older profiles, but never expose the page.
    auto* shared = new QWidget(this); auto* sharedLayout = new QVBoxLayout(shared); shared->hide();
    auto* info = new QLabel(tr("Instances shared through your Modrinth account. Install a local copy or update one you previously installed.")); info->setWordWrap(true); sharedLayout->addWidget(info);
    m_shared = new QTreeWidget; m_shared->setHeaderLabels({tr("Instance"), tr("Access")}); m_shared->setRootIsDecorated(false); m_shared->setAlternatingRowColors(true); m_shared->setStyleSheet("QTreeWidget::item { min-height: 34px; }"); m_shared->header()->setSectionResizeMode(0, QHeaderView::Stretch); m_shared->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents); sharedLayout->addWidget(m_shared, 1);
    auto* sharedActions = new QHBoxLayout; sharedLayout->addLayout(sharedActions);
    action(tr("Refresh"), sharedActions, [this] { refreshShared(); });
    action(tr("Join invite"), sharedActions, [this] { joinInvite(); });
    action(tr("Install copy"), sharedActions, [this] { install(); });
    action(tr("Update installed copy"), sharedActions, [this] { install(true); });
    action(tr("Share local instance"), sharedActions, [this] { publish(false); });
    auto* management = new QHBoxLayout; sharedLayout->addLayout(management);
    action(tr("Publish update"), management, [this] { if (!selectedShared().isEmpty()) publish(true); });
    action(tr("Invite player"), management, [this] {
        const QString id = selectedShared(); if (id.isEmpty()) return;
        bool ok; QString user = QInputDialog::getText(this, tr("Invite player"), tr("Modrinth username or user ID"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || !ModrinthAccount::safeId(user)) return;
        m_account->request("/v2/user/" + user, [this, id](QJsonValue v, QString e) {
            if (!e.isEmpty()) { error(e); return; } QString uid = v.toObject().value("id").toString(); if (!ModrinthAccount::safeId(uid)) return;
            m_account->request("/instances/" + id + "/users", [this](QJsonValue, QString e) { error(e.isEmpty() ? tr("Invitation sent.") : e); }, "POST", QJsonObject{{"user_ids", QJsonArray{uid}}}, true);
        });
    });
    action(tr("Members"), management, [this] {
        const QString id = selectedShared(); if (id.isEmpty()) return;
        m_account->request("/instances/" + id + "/users", [this](QJsonValue value, QString e) {
            if (!e.isEmpty()) { error(e); return; }
            QStringList names; for (auto member : value.toObject().value("users").toArray()) {
                auto user = member.toObject(); names << tr("%1 — %2").arg(user.value("id").toString(), user.value("joined_at").isNull() ? tr("Invited") : user.value("join_type").toString());
            }
            QMessageBox::information(this, tr("Shared instance members"), names.isEmpty() ? tr("No members returned.") : names.join('\n'));
        }, "GET", {}, true);
    });
    action(tr("Create invite link"), management, [this] {
        auto id = selectedShared(); if (id.isEmpty()) return;
        m_account->request("/instances/" + id + "/invites", [this](QJsonValue v, QString e) {
            if (!e.isEmpty()) { error(e); return; }
            auto invite = v.toObject().value("id").toString(); if (!ModrinthAccount::safeId(invite)) { error(tr("Invalid invitation returned by Modrinth.")); return; }
            QString url = "https://modrinth.com/share/" + invite;
            QApplication::clipboard()->setText(url);
            error(tr("Invite link copied. It expires in one day and allows one use."));
        }, "POST", QJsonObject{{"max_age", 86400}, {"max_uses", 1}}, true);
    });
    auto* more = action(tr("More"), management, [] {});
    auto* menu = new QMenu(more); more->setMenu(menu);
    menu->addAction(tr("Accept invitation"), this, [this] {
        auto id = selectedShared(); if (id.isEmpty()) return;
        m_account->request("/instances/" + id + "/invites/pending", [this](QJsonValue, QString e) { if (!e.isEmpty()) error(e); else refreshShared(); }, "POST", {}, true);
    });
    menu->addAction(tr("Decline invitation"), this, [this] {
        auto id = selectedShared(); if (id.isEmpty()) return;
        if (QMessageBox::question(this, tr("Decline invitation"), tr("Decline the selected shared instance invitation?")) != QMessageBox::Yes) return;
        m_account->request("/instances/" + id + "/invites/pending", [this](QJsonValue, QString e) { if (!e.isEmpty()) error(e); else refreshShared(); }, "DELETE", {}, true);
    });
    menu->addAction(tr("Remove member"), this, [this] {
        auto id = selectedShared(); if (id.isEmpty()) return;
        bool ok; auto uid = QInputDialog::getText(this, tr("Remove member"), tr("Member's Modrinth user ID"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || !ModrinthAccount::safeId(uid)) return;
        if (QMessageBox::question(this, tr("Remove member"), tr("Remove %1 from this shared instance?").arg(uid)) != QMessageBox::Yes) return;
        m_account->request("/instances/" + id + "/users", [this](QJsonValue, QString e) { error(e.isEmpty() ? tr("Member removed.") : e); }, "DELETE", QJsonObject{{"user_ids", QJsonArray{uid}}}, true);
    });
    m_cancelTransfer = new QPushButton(tr("Cancel transfer")); management->addWidget(m_cancelTransfer);
    connect(m_cancelTransfer, &QPushButton::clicked, this, [this] { m_cancelled->store(true); error(tr("Cancelling transfer…")); });
    management->addStretch();
    m_status = new QLabel; m_status->setWordWrap(true); m_status->setTextFormat(Qt::PlainText); layout->addWidget(m_status);
    m_account = new ModrinthAccount(APPLICATION->dataRoot() + "/modrinth-account.json", this);
    connect(m_login, &QPushButton::clicked, m_account, &ModrinthAccount::beginLogin);
    connect(cancel, &QPushButton::clicked, m_account, &ModrinthAccount::cancelLogin);
    connect(m_logout, &QPushButton::clicked, this, [this] { m_cancelled->store(true); m_account->logout(); });
    connect(m_account, &ModrinthAccount::message, this, &ModrinthPage::error);
    connect(m_account, &ModrinthAccount::loginCandidate, this, [this](QString username) {
        if (QMessageBox::question(this, tr("Confirm Modrinth account"), tr("Sign in to Levoria as %1?").arg(username)) == QMessageBox::Yes) m_account->acceptLogin(); else m_account->cancelLogin();
    });
    connect(m_account, &ModrinthAccount::changed, this, [this] {
        m_relationships = {}; m_users = {}; m_statuses = {}; m_friends->clear(); m_shared->clear();
        m_identity->setText(m_account->loggedIn() ? tr("Signed in as %1").arg(m_account->username()) : tr("Sign in to see your friends."));
        setBusy(m_busy); if (m_account->loggedIn()) refreshFriends();
    });
    connect(m_account, &ModrinthAccount::friendsChanged, this, &ModrinthPage::refreshFriends);
    connect(m_account, &ModrinthAccount::statusesChanged, this, [this](QJsonObject statuses) { m_statuses = statuses; renderFriends(); });
    setBusy(false); QTimer::singleShot(0, m_account, &ModrinthAccount::restore);
}
ModrinthPage::~ModrinthPage() { m_cancelled->store(true); }
void ModrinthPage::selectPage(int) { static_cast<QTabWidget*>(m_tabs)->setCurrentIndex(0); if (auto* title = findChild<QLabel*>("libraryTitle")) title->setText(tr("Friends")); }
void ModrinthPage::error(QString text) { m_status->setText(text); }
void ModrinthPage::setBusy(bool busy) {
    m_busy = busy; m_cancelTransfer->setVisible(busy); for (auto* action : m_actions) action->setEnabled(!busy && m_account->loggedIn());
    m_login->setEnabled(!busy); m_logout->setEnabled(!busy && m_account->loggedIn());
}
void ModrinthPage::refreshFriends()
{
    m_account->request("/v3/friends", [this](QJsonValue value, QString e) {
        if (!e.isEmpty()) { error(e); return; } m_relationships = value.toArray(); QJsonArray ids;
        for (auto relation : m_relationships) { auto r = relation.toObject(); ids.append(r.value("id").toString() == m_account->userId() ? r.value("friend_id") : r.value("id")); }
        renderFriends(); if (ids.isEmpty()) { error(tr("No friends yet. Add a Modrinth username to send a request.")); return; }
        // Modrinth accepts at most a bounded batch; keep the display useful even if a name lookup fails.
        if (ids.size() > 100) ids = QJsonArray();
        if (ids.isEmpty()) return;
        QString query = QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(QJsonDocument(ids).toJson(QJsonDocument::Compact))));
        m_account->request("/v2/users?ids=" + query, [this](QJsonValue users, QString e) { if (!e.isEmpty()) { error(e); return; } for (auto value : users.toArray()) { auto u = value.toObject(); m_users.insert(u.value("id").toString(), u); } renderFriends(); });
    });
}
void ModrinthPage::renderFriends()
{
    QString selected; if (auto* item = m_friends->currentItem()) selected = item->data(0, Qt::UserRole).toString();
    m_friends->clear();
    for (auto relation : m_relationships) {
        auto r = relation.toObject(); bool outgoing = r.value("id").toString() == m_account->userId();
        QString id = r.value(outgoing ? "friend_id" : "id").toString(); if (!ModrinthAccount::safeId(id)) continue;
        QString state = r.value("accepted").toBool() ? "accepted" : outgoing ? "outgoing" : "incoming";
        QString status = state == "incoming" ? tr("Incoming request") : state == "outgoing" ? tr("Request sent") : tr("Offline / status unavailable");
        if (state == "accepted" && m_statuses.contains(id)) { auto profile = m_statuses.value(id).toObject().value("profile_name").toString(); status = profile.isEmpty() ? tr("Online") : tr("Playing %1").arg(profile); }
        auto* item = new QTreeWidgetItem(m_friends, {m_users.value(id).toObject().value("username").toString(id), status});
        item->setData(0, Qt::UserRole, id); item->setData(0, Qt::UserRole + 1, state); if (id == selected) m_friends->setCurrentItem(item);
    }
    m_friends->resizeColumnToContents(0);
}
QString ModrinthPage::selectedShared() const { auto* item = m_shared->currentItem(); return item ? item->data(0, Qt::UserRole).toString() : QString(); }
void ModrinthPage::refreshShared()
{
    m_account->request("/instances?user=" + m_account->userId(), [this](QJsonValue value, QString e) {
        if (!e.isEmpty()) { error(e); return; } m_shared->clear();
        for (auto entry : value.toArray()) {
            const QString id = entry.toString(); if (!ModrinthAccount::safeId(id)) continue;
            auto* item = new QTreeWidgetItem(m_shared, {id, tr("Loading…")}); item->setData(0, Qt::UserRole, id);
            m_account->request("/instances/" + id, [this, id](QJsonValue v, QString e) {
                for (int i = 0; i < m_shared->topLevelItemCount(); ++i) { auto* row = m_shared->topLevelItem(i); if (row->data(0, Qt::UserRole).toString() != id) continue;
                    row->setText(0, v.toObject().value("name").toString(id)); row->setText(1, !e.isEmpty() ? tr("Unavailable") : v.toObject().value("quarantine").toBool() ? tr("Quarantined") : tr("Available")); }
            }, "GET", {}, true);
        }
        if (value.toArray().isEmpty()) error(tr("No shared instances yet. Join an invite or share a local instance."));
    }, "GET", {}, true);
}
void ModrinthPage::joinInvite()
{
    bool ok; QString invite = QInputDialog::getText(this, tr("Join shared instance"), tr("Modrinth invite link or invite ID"), QLineEdit::Normal, {}, &ok).trimmed(); if (!ok) return;
    if (invite.startsWith("https://")) { QUrl url(invite); if (url.host() != "modrinth.com") { error(tr("Use a Modrinth invite link.")); return; } invite = url.path().section('/', -1); }
    if (!ModrinthAccount::safeId(invite)) { error(tr("Invalid invite.")); return; }
    m_account->request("/invites/" + invite, [this, invite](QJsonValue v, QString e) {
        if (!e.isEmpty()) { error(e); return; } auto info = v.toObject(); QString id = info.value("instance_id").toString(); if (!ModrinthAccount::safeId(id)) return;
        if (QMessageBox::question(this, tr("Join shared instance"), tr("Join %1?").arg(info.value("instance_name").toString())) != QMessageBox::Yes) return;
        m_account->request("/instances/" + id + "/invites/" + invite, [this](QJsonValue, QString e) { if (!e.isEmpty()) error(e); else refreshShared(); }, "POST", {}, true);
    }, "GET", {}, true);
}
void ModrinthPage::install(bool update)
{
    QString id = selectedShared(); if (id.isEmpty()) return; QString name = m_shared->currentItem()->text(0);
    QString original;
    if (update) {
        QStringList names, ids;
        for (int i = 0; i < APPLICATION->instances()->count(); ++i) {
            auto* inst = APPLICATION->instances()->at(i); if (inst->isRunning()) continue;
            QFile link(inst->gameRoot() + "/.levoria-shared.json"); if (!link.open(QIODevice::ReadOnly)) continue;
            if (QJsonDocument::fromJson(link.read(16384)).object().value("id").toString() == id) { names << inst->name(); ids << inst->id(); }
        }
        if (ids.isEmpty()) { error(tr("No stopped local copy of this shared instance was found.")); return; }
        bool ok; auto chosen = QInputDialog::getItem(this, tr("Update shared instance"), tr("Local instance to update"), names, 0, false, &ok);
        if (!ok) return;
        original = ids[names.indexOf(chosen)];
    }
    auto scratch = std::make_shared<QTemporaryDir>(); if (!scratch->isValid()) { error(tr("Could not create a temporary folder.")); return; }
    m_cancelled = std::make_shared<std::atomic_bool>(false); setBusy(true); error(tr("Preparing shared instance download…"));
    auto* watcher = new QFutureWatcher<SharedResult>(this);
    connect(watcher, &QFutureWatcher<SharedResult>::finished, this, [this, watcher, scratch, original] {
        auto result = watcher->result(); watcher->deleteLater(); setBusy(false);
        if (!result.error.isEmpty()) { error(result.error); return; }
        emit installRequested(result.pack, result.name, original); error(tr("Instance import finished. Check the library for the result."));
    });
    QString token = m_account->token(); auto cancelled = m_cancelled;
    watcher->setFuture(QtConcurrent::run([token, id, name, scratch, cancelled] { return SharedInstanceService::download(token, id, name, scratch->path() + "/shared.mrpack", cancelled); }));
}
void ModrinthPage::publish(bool update)
{
    QString id = update ? selectedShared() : QString(); QDialog dialog(this); dialog.setWindowTitle(update ? tr("Publish shared update") : tr("Share local instance"));
    auto* layout = new QVBoxLayout(&dialog); auto* choice = new QComboBox;
    for (int i = 0; i < APPLICATION->instances()->count(); ++i) { auto* inst = APPLICATION->instances()->at(i); if (!inst->isRunning()) choice->addItem(inst->name(), inst->id()); }
    layout->addWidget(new QLabel(tr("Choose a stopped instance:"))); layout->addWidget(choice);
    auto* configs = new QCheckBox(tr("Include the config folder")); layout->addWidget(configs);
    auto* detail = new QLabel(tr("Publishes enabled mods, resource packs and shaders to Modrinth. Worlds, accounts, logs and game options are excluded. If you include configs, review them first for private information.")); detail->setWordWrap(true); layout->addWidget(detail);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept); connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || choice->currentIndex() < 0) return;
    auto inst = APPLICATION->instances()->getInstanceById(choice->currentData().toString()); if (!inst || inst->isRunning()) { error(tr("Stop the instance before sharing.")); return; }
    auto scratch = std::make_shared<QTemporaryDir>(); if (!scratch->isValid()) return;
    QString root = inst->gameRoot(), name = inst->name(), token = m_account->token(); bool includeConfigs = configs->isChecked();
    m_cancelled = std::make_shared<std::atomic_bool>(false); auto cancelled = m_cancelled; setBusy(true); error(tr("Publishing shared instance…"));
    auto* watcher = new QFutureWatcher<SharedResult>(this);
    connect(watcher, &QFutureWatcher<SharedResult>::finished, this, [this, watcher, scratch] {
        auto result = watcher->result(); watcher->deleteLater(); setBusy(false); refreshShared();
        error(result.error.isEmpty() ? tr("Shared instance published. Select it to invite players.") : result.error);
    });
    watcher->setFuture(QtConcurrent::run([token, root, name, id, includeConfigs, scratch, cancelled] { return SharedInstanceService::publish(token, root, name, id, includeConfigs, scratch->path(), cancelled); }));
}
}
