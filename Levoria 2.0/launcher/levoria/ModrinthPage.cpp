// SPDX-License-Identifier: GPL-3.0-only
#include "ModrinthPage.h"
#include "ModrinthAccount.h"
#include "Application.h"

#include <QApplication>
#include <QFrame>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace Levoria {
namespace {
QIcon friendAvatar(const QString& name, bool online)
{
    QPixmap pixmap(34, 34);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor::fromHsv(int(qHash(name) % 360), 105, 205));
    painter.drawEllipse(QRectF(2, 2, 28, 28));
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(14);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(2, 2, 28, 28), Qt::AlignCenter, name.left(1).toUpper());
    if (online) {
        painter.setPen(QPen(Qt::white, 2));
        painter.setBrush(QColor("#20c878"));
        painter.drawEllipse(QRectF(23, 23, 9, 9));
    }
    return QIcon(pixmap);
}
}

ModrinthPage::ModrinthPage(QWidget* parent) : QWidget(parent)
{
    setObjectName("friendsSidebar");
    setMinimumWidth(230);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 8, 2, 2);
    layout->setSpacing(7);

    auto* tools = new QHBoxLayout;
    tools->setSpacing(6);
    auto* add = new QToolButton(this);
    add->setObjectName("addFriendButton");
    add->setAccessibleName(tr("Add friend"));
    add->setToolTip(tr("Add a Modrinth friend"));
    add->setFixedSize(30, 30);
    add->setText(QStringLiteral("+"));
    QIcon addIcon = QIcon::fromTheme("contact-new");
    if (addIcon.isNull()) addIcon = QIcon::fromTheme("list-add");
    if (!addIcon.isNull()) add->setIcon(addIcon);
    m_search = new QLineEdit(this);
    m_search->setObjectName("friendSearch");
    m_search->setPlaceholderText(tr("Search friends…"));
    m_search->setClearButtonEnabled(true);
    m_search->setAccessibleName(tr("Search friends"));
    tools->addWidget(add);
    tools->addWidget(m_search, 1);
    layout->addLayout(tools);

    m_friends = new QTreeWidget(this);
    m_friends->setObjectName("friendList");
    m_friends->setHeaderHidden(true);
    m_friends->setRootIsDecorated(true);
    m_friends->setIndentation(13);
    m_friends->setIconSize(QSize(34, 34));
    m_friends->setFrameShape(QFrame::NoFrame);
    m_friends->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_friends->setContextMenuPolicy(Qt::CustomContextMenu);
    m_friends->setStyleSheet(
        "QTreeWidget#friendList { background: transparent; border: none; }"
        "QTreeWidget#friendList::item { min-height: 38px; padding: 1px; border: none; }"
        "QTreeWidget#friendList::item:children { min-height: 30px; font-weight: 600; }"
    );
    layout->addWidget(m_friends, 1);

    m_identity = new QLabel(this);
    m_identity->setObjectName("friendIdentity");
    m_identity->setWordWrap(true);
    m_identity->setTextFormat(Qt::PlainText);
    layout->addWidget(m_identity);
    auto* accountRow = new QHBoxLayout;
    m_accountButton = new QPushButton(tr("Sign in to Modrinth"), this);
    m_accountButton->setObjectName("friendAccountButton");
    m_logout = new QPushButton(tr("Sign out"), this);
    m_logout->setObjectName("friendLogoutButton");
    accountRow->addWidget(m_accountButton, 1);
    accountRow->addWidget(m_logout);
    layout->addLayout(accountRow);
    m_status = new QLabel(this);
    m_status->setObjectName("friendStatus");
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    layout->addWidget(m_status);

    m_account = new ModrinthAccount(APPLICATION->dataRoot() + "/modrinth-account.json", this);
    connect(add, &QToolButton::clicked, this, &ModrinthPage::addFriend);
    connect(m_search, &QLineEdit::textChanged, this, [this] { renderFriends(); });
    connect(m_accountButton, &QPushButton::clicked, this, [this] {
        if (m_account->loggedIn()) refreshFriends();
        else m_account->beginLogin();
    });
    connect(m_logout, &QPushButton::clicked, m_account, &ModrinthAccount::logout);
    connect(m_account, &ModrinthAccount::message, this, &ModrinthPage::error);
    connect(m_account, &ModrinthAccount::loginCandidate, this, [this](const QString& username) {
        if (QMessageBox::question(this, tr("Confirm Modrinth account"), tr("Sign in to Levoria as %1?").arg(username)) == QMessageBox::Yes)
            m_account->acceptLogin();
        else
            m_account->cancelLogin();
    });
    connect(m_account, &ModrinthAccount::changed, this, [this] {
        m_relationships = {};
        m_users = {};
        m_statuses = {};
        updateAccountUi();
        renderFriends();
        if (m_account->loggedIn()) refreshFriends();
    });
    connect(m_account, &ModrinthAccount::friendsChanged, this, &ModrinthPage::refreshFriends);
    connect(m_account, &ModrinthAccount::statusesChanged, this, [this](const QJsonObject& statuses) {
        m_statuses = statuses;
        renderFriends();
    });
    connect(m_friends, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (item && item->data(0, Qt::UserRole + 1).toString() == "incoming") acceptFriend(item);
    });
    connect(m_friends, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& position) {
        auto* item = m_friends->itemAt(position);
        if (!item || item->data(0, Qt::UserRole).toString().isEmpty()) return;
        QMenu menu(this);
        const QString state = item->data(0, Qt::UserRole + 1).toString();
        if (state == "incoming") menu.addAction(tr("Accept request"), this, [this, item] { acceptFriend(item); });
        menu.addAction(state == "accepted" ? tr("Remove friend") : tr("Cancel / decline request"), this, [this, item] { removeFriend(item); });
        menu.exec(m_friends->viewport()->mapToGlobal(position));
    });

    updateAccountUi();
    renderFriends();
    QTimer::singleShot(0, m_account, &ModrinthAccount::restore);
}

void ModrinthPage::updateAccountUi()
{
    const bool loggedIn = m_account->loggedIn();
    m_identity->setText(loggedIn ? tr("Signed in as %1").arg(m_account->username()) : tr("Sign in to use Modrinth friends."));
    m_accountButton->setText(loggedIn ? tr("Refresh friends") : tr("Sign in to Modrinth"));
    m_logout->setVisible(loggedIn);
    m_search->setEnabled(loggedIn);
    if (auto* add = findChild<QToolButton*>("addFriendButton")) add->setEnabled(loggedIn);
}

void ModrinthPage::error(const QString& text)
{
    m_status->setText(text);
}

void ModrinthPage::addFriend()
{
    if (!m_account->loggedIn()) { error(tr("Sign in to Modrinth first.")); return; }
    bool accepted = false;
    const QString username = QInputDialog::getText(this, tr("Add friend"), tr("Modrinth username or user ID"), QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || username.isEmpty()) return;
    if (!ModrinthAccount::safeId(username)) { error(tr("Enter a valid Modrinth username or user ID.")); return; }
    m_account->request("/v2/user/" + username, [this](QJsonValue value, QString requestError) {
        if (!requestError.isEmpty()) { error(requestError); return; }
        const QString id = value.toObject().value("id").toString();
        if (!ModrinthAccount::safeId(id)) { error(tr("User not found.")); return; }
        m_account->request("/v3/friend/" + id, [this](QJsonValue, QString friendError) {
            if (!friendError.isEmpty()) error(friendError);
            else { error(tr("Friend request sent.")); refreshFriends(); }
        }, "POST");
    });
}

void ModrinthPage::acceptFriend(QTreeWidgetItem* item)
{
    const QString id = item ? item->data(0, Qt::UserRole).toString() : QString();
    if (!ModrinthAccount::safeId(id)) return;
    m_account->request("/v3/friend/" + id, [this](QJsonValue, QString requestError) {
        if (!requestError.isEmpty()) error(requestError);
        else { error(tr("Friend request accepted.")); refreshFriends(); }
    }, "POST");
}

void ModrinthPage::removeFriend(QTreeWidgetItem* item)
{
    const QString id = item ? item->data(0, Qt::UserRole).toString() : QString();
    if (!ModrinthAccount::safeId(id)) return;
    if (QMessageBox::question(this, tr("Remove friend"), tr("Remove or decline %1?").arg(item->text(0))) != QMessageBox::Yes) return;
    m_account->request("/v3/friend/" + id, [this](QJsonValue, QString requestError) {
        if (!requestError.isEmpty()) error(requestError);
        else refreshFriends();
    }, "DELETE");
}

void ModrinthPage::refreshFriends()
{
    if (!m_account->loggedIn()) { renderFriends(); return; }
    m_account->request("/v3/friends", [this](QJsonValue value, QString requestError) {
        if (!requestError.isEmpty()) { error(requestError); return; }
        m_relationships = value.toArray();
        QJsonArray ids;
        for (const auto& relation : m_relationships) {
            const auto object = relation.toObject();
            ids.append(object.value(object.value("id").toString() == m_account->userId() ? "friend_id" : "id"));
        }
        renderFriends();
        if (ids.isEmpty()) { error(tr("No friends yet. Use + to send a request.")); return; }
        if (ids.size() > 100) { error(tr("Too many friends to refresh at once.")); return; }
        const QString query = QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(QJsonDocument(ids).toJson(QJsonDocument::Compact))));
        m_account->request("/v2/users?ids=" + query, [this](QJsonValue users, QString userError) {
            if (!userError.isEmpty()) { error(userError); return; }
            for (const auto& value : users.toArray()) {
                const auto user = value.toObject();
                m_users.insert(user.value("id").toString(), user);
            }
            error({});
            renderFriends();
        });
    });
}

void ModrinthPage::renderFriends()
{
    QString selected;
    if (auto* item = m_friends->currentItem()) selected = item->data(0, Qt::UserRole).toString();
    const QString filter = m_search->text().trimmed();
    m_friends->clear();
    auto* requests = new QTreeWidgetItem;
    auto* online = new QTreeWidgetItem;
    auto* offline = new QTreeWidgetItem;
    for (auto* group : {requests, online, offline}) group->setFlags(Qt::ItemIsEnabled);
    int requestCount = 0, onlineCount = 0, offlineCount = 0;

    for (const auto& relation : m_relationships) {
        const auto object = relation.toObject();
        const bool outgoing = object.value("id").toString() == m_account->userId();
        const QString id = object.value(outgoing ? "friend_id" : "id").toString();
        if (!ModrinthAccount::safeId(id)) continue;
        const QString state = object.value("accepted").toBool() ? "accepted" : outgoing ? "outgoing" : "incoming";
        const QString name = m_users.value(id).toObject().value("username").toString(id);
        if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive)) continue;
        const bool isOnline = state == "accepted" && m_statuses.contains(id);
        auto* parent = state != "accepted" ? requests : isOnline ? online : offline;
        QString detail;
        if (state == "incoming") detail = tr("Incoming request");
        else if (state == "outgoing") detail = tr("Request sent");
        else if (isOnline) detail = m_statuses.value(id).toObject().value("profile_name").toString();
        auto* item = new QTreeWidgetItem(parent, {detail.isEmpty() ? name : tr("%1\n%2").arg(name, detail)});
        item->setIcon(0, friendAvatar(name, isOnline));
        item->setData(0, Qt::UserRole, id);
        item->setData(0, Qt::UserRole + 1, state);
        if (id == selected) m_friends->setCurrentItem(item);
        if (state != "accepted") ++requestCount;
        else if (isOnline) ++onlineCount;
        else ++offlineCount;
    }

    requests->setText(0, tr("Requests - %1").arg(requestCount));
    online->setText(0, tr("Online - %1").arg(onlineCount));
    offline->setText(0, tr("Offline - %1").arg(offlineCount));
    if (requestCount) m_friends->addTopLevelItem(requests); else delete requests;
    m_friends->addTopLevelItem(online);
    m_friends->addTopLevelItem(offline);
    m_friends->expandAll();
}
}
