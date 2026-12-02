// SPDX-License-Identifier: GPL-3.0-only
#include "ToolsWidget.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QTreeWidget>
#include <QSignalBlocker>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSaveFile>
#include <QFile>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QDialog>
#include <QTableWidget>
#include <QHeaderView>
#include <QTimer>
#include <QTreeView>
#include <QVariantAnimation>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace Levoria {
namespace {
class ToggleSwitch final : public QCheckBox {
public:
    explicit ToggleSwitch(QWidget* parent = nullptr) : QCheckBox(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setFixedSize(46, 26);
        setFocusPolicy(Qt::StrongFocus);
        setProperty("knobPosition", m_position);
        m_animation = new QVariantAnimation(this);
        m_animation->setDuration(160);
        m_animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            m_position = value.toReal(); setProperty("knobPosition", m_position); update();
        });
        connect(this, &QCheckBox::toggled, this, [this](bool checked) {
            m_animation->stop(); m_animation->setStartValue(m_position); m_animation->setEndValue(checked ? 1.0 : 0.0); m_animation->start();
        });
    }

    QSize sizeHint() const override { return {46, 26}; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF track(1, 3, 44, 20);
        const QColor off = palette().color(QPalette::Base);
        const QColor on = palette().color(QPalette::Highlight);
        painter.setPen(QPen(isChecked() ? on : palette().color(QPalette::Mid), 1));
        painter.setBrush(isChecked() ? on : off);
        painter.drawRoundedRect(track, 10, 10);
        const qreal knobX = 5.0 + (20.0 * m_position);
        QColor offKnob = palette().color(QPalette::Text); offKnob.setAlpha(165);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isEnabled() ? (m_position > 0.5 ? QColor(Qt::white) : offKnob) : palette().color(QPalette::Mid));
        painter.drawEllipse(QRectF(knobX, 5, 16, 16));
        if (hasFocus()) {
            QPen focus(palette().color(QPalette::Highlight)); focus.setWidth(1); painter.setPen(focus); painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(0.5, 0.5, 45, 25), 12, 12);
        }
    }

private:
    QVariantAnimation* m_animation = nullptr;
    qreal m_position = 0.0;
};

QPushButton* button(const QString& text, QBoxLayout* layout, const std::function<void()>& callback)
{
    auto* b = new QPushButton(text);
    layout->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, b, callback);
    return b;
}
QLabel* description(const QString& text, QBoxLayout* layout)
{
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    layout->addWidget(label);
    return label;
}
QComboBox* instancePicker(const QList<ToolInstance>& instances, const QString& selected, QBoxLayout* layout)
{
    auto* box = new QComboBox;
    for (const auto& i : instances) box->addItem(i.name, i.id);
    int index = box->findData(selected);
    if (index >= 0) box->setCurrentIndex(index);
    layout->addWidget(box);
    return box;
}
QByteArray fileHash(const QByteArray& bytes) { return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256); }
}
ToolsWidget::ToolsWidget(std::function<QList<ToolInstance>()> instances, QString selected, QWidget* parent, int initialTab)
    : QWidget(parent), m_instances(std::move(instances)), m_selected(std::move(selected))
{
    setObjectName("LevoriaToolsWidget");
    setWindowTitle(tr("Levoria — Instance tools"));
    resize(1100, 730);
    auto* layout = new QVBoxLayout(this);
    auto* tabs = m_pages = new QStackedWidget;
    tabs->addWidget(screenshotsPage());
    tabs->addWidget(syncPage());
    tabs->addWidget(gameSettingsPage());
    tabs->setCurrentIndex(initialTab);
    layout->addWidget(tabs);
    auto* discord = new QCheckBox(tr("Show Levoria activity in Discord"));
    QSettings preferences(QDir::current().filePath("levoria-tools.ini"), QSettings::IniFormat);
    discord->setChecked(preferences.value("DiscordEnabled", false).toBool());
    connect(discord, &QCheckBox::toggled, this, [](bool checked) {
        QSettings preferences(QDir::current().filePath("levoria-tools.ini"), QSettings::IniFormat);
        preferences.setValue("DiscordEnabled", checked);
    });
    layout->addWidget(discord);
    discord->hide();
    auto* close = new QDialogButtonBox;
    close->setObjectName("levoriaToolButtons");
    layout->addWidget(close);
    for (const auto& instance : m_instances()) m_snapshot += instance.id + '\n' + instance.root + '\n' + instance.name + '\n' + QString::number(instance.running) + '\n';
}

QWidget* ToolsWidget::filesPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    description(tr("Browse instance files and edit text configurations. Each save keeps a backup. Stop the instance before editing."), layout);
    auto* picker = instancePicker(m_instances(), m_selected, layout);
    auto* split = new QSplitter;
    auto* tree = new QTreeView;
    auto* model = new QFileSystemModel(tree);
    model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    tree->setModel(model);
    tree->setColumnWidth(0, 250);
    auto* editor = new QPlainTextEdit;
    editor->setObjectName("levoriaFileEditor");
    editor->setPlaceholderText(tr("Select a text file (up to 2 MiB)."));
    editor->setReadOnly(true);
    split->addWidget(tree);
    split->addWidget(editor);
    split->setStretchFactor(1, 2);
    layout->addWidget(split);
    auto* status = description(QString(), layout);
    struct State { QString root, relative, id; QByteArray original; };
    auto state = std::make_shared<State>();
    auto discard = [this, editor] {
        return !editor->document()->isModified() || QMessageBox::question(this, tr("Unsaved changes"), tr("Discard the unsaved edits?")) == QMessageBox::Yes;
    };
    auto refreshRoot = [this, state, model, tree, editor, picker, status] {
        state->root.clear(); state->relative.clear(); state->id = picker->currentData().toString();
        for (const auto& i : m_instances()) if (i.id == state->id) state->root = i.root;
        editor->clear(); editor->setReadOnly(true);
        tree->setEnabled(!state->root.isEmpty());
        if (!state->root.isEmpty()) tree->setRootIndex(model->setRootPath(state->root));
        status->setText(state->root);
    };
    connect(picker, &QComboBox::activated, page, [discard, refreshRoot, state, picker] {
        if (discard()) refreshRoot(); else picker->setCurrentIndex(picker->findData(state->id));
    });
    refreshRoot();
    connect(tree, &QTreeView::clicked, page, [this, model, state, editor, status, discard](const QModelIndex& index) {
        auto path = model->filePath(index);
        if (!QFileInfo(path).isFile() || !discard()) return;
        auto relative = QDir(state->root).relativeFilePath(path);
        if (!InstanceSync::safePath(state->root, relative)) { status->setText(tr("Symbolic links cannot be edited.")); return; }
        QFile file(path);
        if (file.size() > 2 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) { status->setText(tr("File is unreadable or exceeds the 2 MiB editor limit.")); return; }
        auto bytes = file.readAll();
        if (bytes.contains('\0') || QString::fromUtf8(bytes).toUtf8() != bytes) { status->setText(tr("This is not a UTF-8 text file. Use Open folder to access it.")); return; }
        state->relative = relative; state->original = bytes;
        editor->setPlainText(QString::fromUtf8(bytes)); editor->document()->setModified(false);
        bool running = false;
        for (const auto& i : m_instances()) if (i.id == state->id) running = i.running;
        editor->setReadOnly(running); status->setText(relative);
    });
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    button(tr("Open folder"), actions, [state] { if (!state->root.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(state->root)); });
    button(tr("Save with backup"), actions, [this, state, editor, status] {
        if (state->relative.isEmpty() || editor->isReadOnly()) return;
        bool writable = false;
        for (const auto& i : m_instances()) if (i.id == state->id && i.root == state->root && !i.running) writable = true;
        if (!writable) { status->setText(tr("This instance moved, was removed, or is running. Reload it before saving.")); return; }
        if (!InstanceSync::safePath(state->root, state->relative)) { status->setText(tr("The file path changed. Reload it before saving.")); return; }
        QFile current(QDir(state->root).filePath(state->relative));
        if (!current.open(QIODevice::ReadOnly) || fileHash(current.readAll()) != fileHash(state->original)) {
            status->setText(tr("The file changed outside the editor. Reopen it to avoid overwriting those changes.")); return;
        }
        current.close();
        QString error;
        auto backup = QStringLiteral(".levoria-backups/%1/%2").arg(QUuid::createUuid().toString(QUuid::Id128), state->relative);
        auto bytes = editor->toPlainText().toUtf8();
        if (state->original.contains("\r\n")) bytes.replace("\n", "\r\n");
        if (!InstanceSync::writeFile(state->root, backup, state->original, &error) || !InstanceSync::writeFile(state->root, state->relative, bytes, &error)) { status->setText(error); return; }
        state->original = bytes; editor->document()->setModified(false); status->setText(tr("Saved. Backup: %1").arg(backup));
    });
    return page;
}

QWidget* ToolsWidget::gameSettingsPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    description(tr("Search and edit the values stored in options.txt, including mod keybindings. Minecraft must be stopped. Synced options affect the other participating instances at the next sync."), layout);
    auto* picker = instancePicker(m_instances(), m_selected, layout);
    auto* search = new QLineEdit;
    search->setPlaceholderText(tr("Search game options or keybindings")); layout->addWidget(search);
    auto* table = new QTableWidget(0, 3);
    table->setHorizontalHeaderLabels({tr("Option"), tr("Stored value"), tr("Sync")});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table->verticalHeader()->hide(); layout->addWidget(table);
    auto* status = description(QString(), layout);
    struct State { QByteArray original; QString root, id; bool dirty = false; };
    auto state = std::make_shared<State>();
    auto load = [this, state, picker, table, status] {
        if (state->dirty && QMessageBox::question(this, tr("Unsaved game settings"), tr("Discard the unsaved game settings?")) != QMessageBox::Yes) {
            picker->setCurrentIndex(picker->findData(state->id)); return;
        }
        state->root.clear(); state->id = picker->currentData().toString();
        table->setRowCount(0); state->dirty = false; setProperty("gameSettingsDirty", false);
        bool running = false;
        for (const auto& i : m_instances()) if (i.id == state->id) { state->root = i.root; running = i.running; }
        table->setEnabled(!running);
        if (state->root.isEmpty() || !InstanceSync::safePath(state->root, "options.txt")) { status->setText(tr("No accessible instance selected.")); return; }
        QFile file(QDir(state->root).filePath("options.txt"));
        if (file.size() > 2 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) { status->setText(tr("No readable options.txt found. Launch Minecraft once to create it.")); return; }
        state->original = file.readAll();
        if (state->original.contains('\0') || QString::fromUtf8(state->original).toUtf8() != state->original) {
            status->setText(tr("options.txt is not valid UTF-8 text and cannot be edited here.")); return;
        }
        const auto values = InstanceSync::parseOptions(state->original);
        const auto config = InstanceSync(syncStorage()).configuration();
        auto keys = config.value("keys").toArray();
        QSignalBlocker blocker(table);
        QMap<QString, QStringList> bindings;
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            if (it.key().startsWith("key_") && it.value() != "key.keyboard.unknown" && it.value() != "0") bindings[it.value()].append(it.key());
            int row = table->rowCount(); table->insertRow(row);
            auto* name = new QTableWidgetItem(it.key()); name->setFlags(name->flags() & ~Qt::ItemIsEditable);
            auto* value = new QTableWidgetItem(it.value());
            if (it.key() == "version") value->setFlags(value->flags() & ~Qt::ItemIsEditable);
            auto* sync = new QTableWidgetItem;
            sync->setFlags((sync->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
            sync->setCheckState(keys.contains(it.key()) ? Qt::Checked : Qt::Unchecked);
            if (it.key() == "version") sync->setFlags(Qt::NoItemFlags);
            table->setItem(row, 0, name); table->setItem(row, 1, value); table->setItem(row, 2, sync);
        }
        QStringList conflicts;
        for (auto it = bindings.cbegin(); it != bindings.cend(); ++it) if (it.value().size() > 1) conflicts.append(it.key() + ": " + it.value().join(", "));
        status->setText(running ? tr("Stop the instance to edit its game settings.") : conflicts.isEmpty() ? tr("Game settings loaded. Sync checkboxes update the group's shared key selection.") : tr("Potential keybinding conflicts (some mods intentionally share keys):\n%1").arg(conflicts.join('\n')));
    };
    connect(table, &QTableWidget::itemChanged, page, [this, state] { state->dirty = true; setProperty("gameSettingsDirty", true); });
    connect(picker, &QComboBox::activated, page, [load] { load(); });
    connect(search, &QLineEdit::textChanged, page, [table](const QString& text) {
        for (int row = 0; row < table->rowCount(); ++row) table->setRowHidden(row, !table->item(row, 0)->text().contains(text, Qt::CaseInsensitive));
    });
    auto* actions = new QHBoxLayout; layout->addLayout(actions);
    button(tr("Reload"), actions, load);
    button(tr("Save game settings"), actions, [this, state, table, status] {
        if (state->root.isEmpty() || !table->isEnabled() || table->rowCount() == 0) return;
        auto lease = acquireSyncLease();
        if (!lease) { status->setText(tr("Wait for the current sync or launch to finish preparing.")); return; }
        bool writable = false;
        for (const auto& i : m_instances()) if (i.id == state->id && i.root == state->root && !i.running) writable = true;
        if (!writable) { status->setText(tr("This instance moved, was removed, or is running. Reload it before saving.")); return; }
        if (!InstanceSync::safePath(state->root, "options.txt")) { status->setText(tr("The options path is no longer safe.")); return; }
        QFile current(QDir(state->root).filePath("options.txt"));
        if (!current.open(QIODevice::ReadOnly) || current.readAll() != state->original) { status->setText(tr("options.txt changed outside this editor. Reload before saving.")); return; }
        current.close();
        QMap<QString, QString> values; QJsonArray keys;
        auto config = InstanceSync(syncStorage()).configuration();
        QSet<QString> existingKeys;
        for (const auto& value : config.value("keys").toArray()) existingKeys.insert(value.toString());
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto name = table->item(row, 0)->text(), value = table->item(row, 1)->text();
            if (value.contains('\n') || value.contains('\r')) { status->setText(tr("Option values must fit on one line.")); return; }
            values.insert(name, value);
            if (table->item(row, 2)->checkState() == Qt::Checked) existingKeys.insert(name); else existingKeys.remove(name);
        }
        for (const auto& key : existingKeys) keys.append(key);
        const auto updated = InstanceSync::mergeOptions(state->original, values);
        QString error;
        const auto backup = QStringLiteral(".levoria-backups/%1/options.txt").arg(QUuid::createUuid().toString(QUuid::Id128));
        if (!InstanceSync::writeFile(state->root, backup, state->original, &error) || !InstanceSync::writeFile(state->root, "options.txt", updated, &error)) { status->setText(error); return; }
        state->original = updated; state->dirty = false; setProperty("gameSettingsDirty", false);
        config.insert("keys", keys);
        if (!InstanceSync(syncStorage()).configure(config, &error)) { status->setText(tr("Game settings saved, but sync preferences failed: %1").arg(error)); return; }
        if (auto* keyEditor = findChild<QLineEdit*>("levoriaSyncKeys")) {
            QStringList selectedKeys;
            for (const auto& key : keys) selectedKeys.append(key.toString());
            keyEditor->setText(selectedKeys.join(", "));
        }
        m_savedSyncPreferences.insert("keys", keys);
        updateSyncDirty();
        status->setText(tr("Saved game settings and sync selections. Backup: %1").arg(backup));
    });
    load();
    return page;
}

QWidget* ToolsWidget::screenshotsPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    auto* searchRow = new QHBoxLayout;
    auto* filter = new QLineEdit; filter->setObjectName("screenshotSearch");
    filter->setPlaceholderText(tr("Search screenshots"));
    searchRow->addWidget(filter, 1);
    auto* newGroup = new QPushButton(tr("New group")); newGroup->setObjectName("screenshotNewGroup");
    searchRow->addWidget(newGroup); layout->addLayout(searchRow);
    auto* controls = new QHBoxLayout;
    auto* order = new QComboBox; order->setObjectName("screenshotOrder");
    order->addItem(tr("Newest"), false); order->addItem(tr("Oldest"), true); controls->addWidget(order);
    auto* grouping = new QComboBox; grouping->setObjectName("screenshotGrouping");
    grouping->addItem(tr("Date"), "date"); grouping->addItem(tr("Instance"), "instance"); controls->addWidget(grouping);
    auto* count = new QLabel; count->setObjectName("screenshotCount"); controls->addWidget(count);
    controls->addStretch(); layout->addLayout(controls);
    auto* list = new QListWidget;
    list->setObjectName("screenshotGallery");
    list->setViewMode(QListView::IconMode); list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static); list->setWrapping(true); list->setWordWrap(true);
    list->setIconSize(QSize(300, 169)); list->setGridSize(QSize(326, 220)); list->setSpacing(8);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setStyleSheet("QListWidget { border: 0; background: transparent; }"
                        "QListWidget::item { border: 1px solid palette(mid); border-radius: 10px; padding: 8px; }"
                        "QListWidget::item:selected { border: 2px solid palette(highlight); background: palette(alternate-base); color: palette(text); }");
    layout->addWidget(list, 1);
    auto* status = description(QString(), layout);
    struct State { QImage image; QString path; };
    auto state = std::make_shared<State>();
    auto applyFilter = [list, filter, grouping, count] {
        int shown = 0;
        for (int n = 0; n < list->count(); ++n) {
            auto* item = list->item(n);
            const auto needle = filter->text().trimmed();
            const bool visible = needle.isEmpty() || item->text().contains(needle, Qt::CaseInsensitive) ||
                item->data(Qt::UserRole + 1).toString().contains(needle, Qt::CaseInsensitive);
            item->setHidden(!visible); if (visible) ++shown;
        }
        count->setText(QObject::tr("%1 screenshots · grouped by %2").arg(shown).arg(grouping->currentText().toLower()));
    };
    auto refresh = [this, list, filter, grouping, order, page, status, applyFilter] {
        auto* watcher = new QFutureWatcher<QList<QStringList>>(page);
        status->setText(tr("Finding screenshots…"));
        connect(watcher, &QFutureWatcherBase::finished, page, [watcher, list, grouping, order, status, applyFilter] {
            list->clear();
            auto entries = watcher->result();
            std::sort(entries.begin(), entries.end(), [order](const QStringList& a, const QStringList& b) {
                return order->currentData().toBool() ? a.at(3) < b.at(3) : a.at(3) > b.at(3);
            });
            for (const auto& entry : entries) {
                QImageReader reader(entry.at(1)); reader.setAutoTransform(true); reader.setScaledSize(QSize(600, 338));
                const auto image = reader.read(); if (image.isNull()) continue;
                const auto group = grouping->currentData().toString() == "instance" ? entry.at(2) : QLocale().toString(QDateTime::fromMSecsSinceEpoch(entry.at(3).toLongLong()).date(), QLocale::ShortFormat);
                auto* item = new QListWidgetItem(QIcon(QPixmap::fromImage(image)), entry.at(0) + "\n" + group, list);
                item->setData(Qt::UserRole, entry.at(1)); item->setData(Qt::UserRole + 1, entry.at(2));
                item->setToolTip(entry.at(1)); item->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
            }
            status->clear(); applyFilter();
            watcher->deleteLater();
        });
        const auto instances = m_instances();
        watcher->setFuture(QtConcurrent::run([instances] {
            QList<QStringList> entries;
            for (const auto& i : instances) {
                if (!InstanceSync::safePath(i.root, "screenshots")) continue;
                QDir folder(QDir(i.root).filePath("screenshots"));
                for (const auto& file : folder.entryInfoList({"*.png", "*.jpg", "*.jpeg", "*.webp"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
                    entries.append({file.fileName(), file.absoluteFilePath(), i.name, QString::number(file.lastModified().toMSecsSinceEpoch())});
                    if (entries.size() >= 10000) return entries;
                }
            }
            return entries;
        }));
    };
    connect(filter, &QLineEdit::textChanged, page, [applyFilter] { applyFilter(); });
    connect(grouping, &QComboBox::currentIndexChanged, page, [refresh] { refresh(); });
    connect(order, &QComboBox::currentIndexChanged, page, [refresh] { refresh(); });
    connect(newGroup, &QPushButton::clicked, page, [page, list] {
        bool ok = false; const auto name = QInputDialog::getText(page, QObject::tr("New screenshot group"), QObject::tr("Group name"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        QSettings settings; auto groups = settings.value("ScreenshotGroups").toStringList();
        if (!groups.contains(name)) { groups.append(name); settings.setValue("ScreenshotGroups", groups); }
        if (auto* item = list->currentItem()) settings.setValue("ScreenshotGroup/" + QString::fromLatin1(QCryptographicHash::hash(item->data(Qt::UserRole).toString().toUtf8(), QCryptographicHash::Sha256).toHex()), name);
    });
    connect(list, &QListWidget::currentItemChanged, page, [state, status](QListWidgetItem* item) {
        if (!item) return;
        auto path = item->data(Qt::UserRole).toString();
        QImageReader reader(path);
        const auto size = reader.size();
        if (QFileInfo(path).isSymLink() || !size.isValid() || qint64(size.width()) * size.height() > 32000000) {
            status->setText(QObject::tr("Image is unreadable, a symbolic link, or exceeds 32 megapixels.")); return;
        }
        auto image = reader.read();
        if (image.isNull()) { status->setText(reader.errorString()); return; }
        state->image = image; state->path = path;
        status->setText(QStringLiteral("%1 × %2 — %3").arg(image.width()).arg(image.height()).arg(path));
    });
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    button(tr("Refresh"), actions, refresh);
    button(tr("Rotate"), actions, [state] { if (!state->image.isNull()) state->image = state->image.transformed(QTransform().rotate(90)); });
    button(tr("Crop"), actions, [this, state] {
        if (state->image.isNull()) return;
        QDialog dialog(this); dialog.setWindowTitle(tr("Crop screenshot"));
        QFormLayout form(&dialog);
        QSpinBox x, y, width, height;
        x.setRange(0, state->image.width() - 1); y.setRange(0, state->image.height() - 1);
        width.setRange(1, state->image.width()); width.setValue(state->image.width());
        height.setRange(1, state->image.height()); height.setValue(state->image.height());
        form.addRow(tr("Left"), &x); form.addRow(tr("Top"), &y); form.addRow(tr("Width"), &width); form.addRow(tr("Height"), &height);
        QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form.addRow(&buttons);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() == QDialog::Accepted) {
            state->image = state->image.copy(QRect(x.value(), y.value(), width.value(), height.value()).intersected(state->image.rect()));
        }
    });
    button(tr("Copy image"), actions, [state] { if (!state->image.isNull()) QGuiApplication::clipboard()->setImage(state->image); });
    button(tr("Export PNG…"), actions, [this, state, status] {
        if (state->image.isNull()) return;
        const auto path = QFileDialog::getSaveFileName(this, tr("Export edited screenshot"), QFileInfo(state->path).absolutePath() + '/' + QFileInfo(state->path).completeBaseName() + "-edited.png", tr("PNG images (*.png)"));
        if (path.isEmpty()) return;
        if (QFileInfo(path).absoluteFilePath() == QFileInfo(state->path).absoluteFilePath() || QFileInfo(path).isSymLink()) { status->setText(tr("Choose a new filename to preserve the original screenshot.")); return; }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || !state->image.save(&file, "PNG") || !file.commit()) status->setText(tr("Export failed: %1").arg(file.errorString()));
        else status->setText(tr("Exported %1").arg(path));
    });
    refresh();
    return page;
}

QWidget* ToolsWidget::syncPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page); layout->setContentsMargins(0, 0, 8, 0); layout->setSpacing(8);
    InstanceSync sync(syncStorage());
    QString configError;
    const auto config = sync.configuration(&configError);
    auto* status = description(configError, layout); status->setObjectName("syncSaveStatus");

    auto* participation = new QGroupBox(tr("Instances included in sync")); auto* participationLayout = new QVBoxLayout(participation);
    auto* source = instancePicker(m_instances(), config.value("source").toString(m_selected), participationLayout);
    auto* members = new QListWidget; members->setMaximumHeight(120); members->setObjectName("syncInstances");
    for (const auto& i : m_instances()) {
        auto* item = new QListWidgetItem(i.name, members); item->setData(Qt::UserRole, i.id);
        item->setCheckState(config.value("instances").toArray().contains(i.id) ? Qt::Checked : Qt::Unchecked);
    }
    participationLayout->addWidget(members);
    participation->hide();
    auto* chooseInstances = new QPushButton(tr("Choose instances")); layout->addWidget(chooseInstances, 0, Qt::AlignLeft);
    connect(chooseInstances, &QPushButton::clicked, page, [participation] { participation->setVisible(!participation->isVisible()); });
    layout->addWidget(participation);

    QStringList currentPaths; for (const auto& path : config.value("paths").toArray()) currentPaths.append(path.toString());
    const QStringList managedPaths{"servers.dat", "resourcepacks", "command_history.txt", "hotbar.nbt"};
    QStringList unmanagedPaths = currentPaths; for (const auto& path : managedPaths) unmanagedPaths.removeAll(path);
    QJsonArray currentKeys = config.value("keys").toArray();
    if (!config.contains("keys")) for (const auto& key : {"mouseSensitivity", "invertYMouse", "autoJump", "soundCategory_master", "soundCategory_music"}) currentKeys.append(key);
    auto* keys = new QLineEdit(page); keys->setObjectName("levoriaSyncKeys"); keys->hide();
    QStringList keyNames; for (const auto& key : currentKeys) keyNames.append(key.toString()); keys->setText(keyNames.join(", "));

    struct Switches { QCheckBox *options, *servers, *packs, *history, *hotbars; };
    auto switches = std::make_shared<Switches>();
    auto addRow = [this, page, layout](const QString& title, const QString& detail, bool checked, bool editable, const std::function<void()>& edit) {
        auto* row = new QFrame(page); row->setObjectName("syncOptionRow");
        row->setStyleSheet("QFrame#syncOptionRow { border-bottom: 1px solid palette(mid); } QPushButton { border-radius: 16px; min-width: 32px; min-height: 32px; }");
        auto* line = new QHBoxLayout(row); line->setContentsMargins(0, 8, 4, 8); line->setSpacing(12);
        auto* text = new QVBoxLayout; auto* name = new QLabel(title); QFont font = name->font(); font.setBold(true); name->setFont(font);
        auto* explanation = new QLabel(detail); explanation->setWordWrap(true); explanation->setProperty("syncDescription", true);
        text->addWidget(name); text->addWidget(explanation); line->addLayout(text, 1);
        if (editable) { auto* editButton = new QPushButton(tr("Edit")); editButton->setAccessibleName(tr("Edit %1").arg(title)); connect(editButton, &QPushButton::clicked, page, edit); line->addWidget(editButton); }
        auto* toggle = new ToggleSwitch; toggle->setObjectName("syncToggle" + title.simplified().remove(' ')); toggle->setChecked(checked); toggle->setAccessibleName(title);
        line->addWidget(toggle);
        layout->addWidget(row); return toggle;
    };
    switches->options = addRow(tr("Sync game options"), tr("Use the same game options across your instances."), !currentKeys.isEmpty(), true, [this] { selectPage(2); });
    auto openSelected = [this, source](const QString& relative) {
        QString root; for (const auto& instance : m_instances()) if (instance.id == source->currentData().toString()) root = instance.root;
        if (root.isEmpty()) return;
        const QFileInfo target(QDir(root).filePath(relative));
        QDesktopServices::openUrl(QUrl::fromLocalFile(target.isDir() ? target.absoluteFilePath() : target.absolutePath()));
    };
    switches->servers = addRow(tr("Sync multiplayer servers"), tr("Use the same multiplayer servers across your instances."), currentPaths.contains("servers.dat"), true, [openSelected] { openSelected("servers.dat"); });
    switches->packs = addRow(tr("Sync resource packs"), tr("Use the same resource packs across your instances."), currentPaths.contains("resourcepacks"), true, [openSelected] { openSelected("resourcepacks"); });
    switches->history = addRow(tr("Sync command history"), tr("Use the same command history across your instances."), currentPaths.contains("command_history.txt"), true, [openSelected] { openSelected("command_history.txt"); });
    switches->hotbars = addRow(tr("Sync saved creative hotbars"), tr("Use the same saved creative hotbars across your instances."), currentPaths.contains("hotbar.nbt"), false, {});
    layout->addStretch();

    const auto targetKinds = config.value("targetKinds").toObject();
    m_syncPreferences = [source, members, switches, keys, unmanagedPaths, targetKinds] {
        QJsonArray ids, keyArray, pathArray;
        for (int n = 0; n < members->count(); ++n) if (members->item(n)->checkState() == Qt::Checked) ids.append(members->item(n)->data(Qt::UserRole).toString());
        if (switches->options->isChecked()) for (const auto& key : keys->text().split(',', Qt::SkipEmptyParts)) keyArray.append(key.trimmed());
        for (const auto& path : unmanagedPaths) pathArray.append(path);
        if (switches->servers->isChecked()) pathArray.append("servers.dat");
        if (switches->packs->isChecked()) pathArray.append("resourcepacks");
        if (switches->history->isChecked()) pathArray.append("command_history.txt");
        if (switches->hotbars->isChecked()) pathArray.append("hotbar.nbt");
        const bool enabled = switches->options->isChecked() || switches->servers->isChecked() || switches->packs->isChecked() || switches->history->isChecked() || switches->hotbars->isChecked();
        return QJsonObject{{"enabled", enabled}, {"source", source->currentData().toString()}, {"instances", ids}, {"keys", keyArray}, {"paths", pathArray}, {"targetKinds", targetKinds}};
    };
    m_savedSyncPreferences = m_syncPreferences();
    updateSyncDirty();
    auto markDirty = [this] { updateSyncDirty(); };
    connect(source, &QComboBox::activated, page, markDirty);
    connect(members, &QListWidget::itemChanged, page, markDirty);
    connect(keys, &QLineEdit::textChanged, page, markDirty);
    for (auto* toggle : {switches->options, switches->servers, switches->packs, switches->history, switches->hotbars}) connect(toggle, &QCheckBox::toggled, page, markDirty);
    auto save = [this, status] {
        const auto preferences = m_syncPreferences();
        if (preferences.value("enabled").toBool() && !preferences.value("instances").toArray().contains(preferences.value("source"))) { status->setText(tr("Not saved: include the starting instance in the sync group.")); return false; }
        QString error;
        if (!InstanceSync(syncStorage()).configure(preferences, &error)) { status->setText(tr("Not saved: %1").arg(error)); return false; }
        m_savedSyncPreferences = preferences;
        updateSyncDirty();
        status->setText(tr("Sync preferences saved.")); return true;
    };
    auto* actions = new QHBoxLayout; layout->addLayout(actions);
    button(tr("Save"), actions, [save] { save(); });
    auto* run = new QPushButton(tr("Save and sync now")); actions->addWidget(run);
    connect(run, &QPushButton::clicked, page, [this, save, status, run, page] {
        auto lease = acquireSyncLease();
        if (!lease) { status->setText(tr("Wait for the active sync or synced launch to finish preparing.")); return; }
        if (!save()) return;
        QList<SyncInstance> instances;
        for (const auto& i : m_instances()) instances.append(i);
        run->setEnabled(false); status->setText(tr("Synchronizing…"));
        setProperty("syncRunning", true);
        auto* watcher = new QFutureWatcher<SyncResult>(page);
        connect(watcher, &QFutureWatcherBase::finished, page, [this, watcher, run, status] {
            setProperty("syncRunning", false);
            auto result = watcher->result(); run->setEnabled(true);
            status->setText(QObject::tr("Updated %1 files.").arg(result.written) + (result.errors.isEmpty() ? QString() : '\n' + result.errors.join('\n')));
            watcher->deleteLater();
        });
        watcher->setFuture(QtConcurrent::run([instances, lease] { (void)lease; return InstanceSync(syncStorage()).synchronize(instances); }));
    });
    actions->addStretch();
    return page;
}

void ToolsWidget::updateSyncDirty()
{
    setProperty("syncPreferencesDirty", m_syncPreferences && m_syncPreferences() != m_savedSyncPreferences);
}

bool ToolsWidget::prepareToClose()
{
    updateSyncDirty();
    if (property("syncRunning").toBool()) {
        QMessageBox::information(this, tr("Sync in progress"), tr("Wait for the current sync to finish before closing Levoria."));
        return false;
    }
    if (property("syncPreferencesDirty").toBool() && QMessageBox::question(this, tr("Unsaved sync preferences"), tr("Discard the unsaved sync preferences?")) != QMessageBox::Yes) return false;
    if (property("gameSettingsDirty").toBool() && QMessageBox::question(this, tr("Unsaved game settings"), tr("Discard the unsaved game settings?")) != QMessageBox::Yes) return false;
    auto* editor = findChild<QPlainTextEdit*>("levoriaFileEditor");
    if (editor && editor->document()->isModified() &&
        QMessageBox::question(this, tr("Unsaved changes"), tr("Discard the unsaved file edits?")) != QMessageBox::Yes) return false;
    return true;
}

void ToolsWidget::selectPage(int index)
{
    refreshInstances();
    m_pages->setCurrentIndex(index);
}

void ToolsWidget::refreshInstances()
{
    updateSyncDirty();
    QString snapshot;
    for (const auto& instance : m_instances()) snapshot += instance.id + '\n' + instance.root + '\n' + instance.name + '\n' + QString::number(instance.running) + '\n';
    if (snapshot == m_snapshot) return;
    auto* editor = findChild<QPlainTextEdit*>("levoriaFileEditor");
    if (property("syncRunning").toBool() || property("syncPreferencesDirty").toBool() || property("gameSettingsDirty").toBool() ||
        (editor && editor->document()->isModified())) return;
    m_snapshot = snapshot;
    const int current = m_pages->currentIndex();
    m_syncPreferences = {};
    while (m_pages->count()) { auto* page = m_pages->widget(0); m_pages->removeWidget(page); delete page; }
    m_pages->addWidget(screenshotsPage());
    m_pages->addWidget(syncPage());
    m_pages->addWidget(gameSettingsPage());
    m_pages->setCurrentIndex(current);
}
}
