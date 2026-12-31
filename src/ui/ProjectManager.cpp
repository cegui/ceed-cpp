#include "src/ui/ProjectManager.h"
#include "src/cegui/CEGUIProject.h"
#include "src/cegui/CEGUIProjectItem.h"
#include "src/util/Utils.h"
#include <qaction.h>
#include <qboxlayout.h>
#include <qdir.h>
#include <qevent.h>
#include <qfiledialog.h>
#include <qfilesystemwatcher.h>
#include <qinputdialog.h>
#include <qlineedit.h>
#include <qmenu.h>
#include <qmessagebox.h>
#include <qpainter.h>
#include <qscrollbar.h>
#include <qstyleditemdelegate.h>
#include <qtimer.h>
#include <qtreewidget.h>
#include <algorithm>

enum ItemRole
{
    PathRole = Qt::UserRole + 1, // Absolute path, only files have one
    KeyRole,                     // Identifies a folder in the tree
    PinFolderRole,               // Index in CEGUIProject, only folders of pins have one
    PinnedRole,
    InPinsRole,
    ExpandedRole
};

static const int starWidth = 24;
static const QString pinsKey = "pins";

static QString getPathKey(const QString& path)
{
    const QString cleanPath = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
    return cleanPath.toLower();
#else
    return cleanPath;
#endif
}

// Folders come before files
class ProjectTreeItem : public QTreeWidgetItem
{
public:

    using QTreeWidgetItem::QTreeWidgetItem;

    virtual bool operator <(const QTreeWidgetItem& other) const override
    {
        const bool isFolder = data(0, PathRole).toString().isEmpty();
        const bool isOtherFolder = other.data(0, PathRole).toString().isEmpty();
        if (isFolder != isOtherFolder) return isFolder;
        return QString::localeAwareCompare(text(0), other.text(0)) < 0;
    }
};

// Draws the star which pins a file
class ProjectTreeDelegate : public QStyledItemDelegate
{
public:

    using QStyledItemDelegate::QStyledItemDelegate;

    virtual void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);

        if (index.data(PathRole).toString().isEmpty()) return;

        const bool isPinned = index.data(PinnedRole).toBool();
        const bool isHovered = option.state & QStyle::State_MouseOver;
        if (!isHovered && (!isPinned || index.data(InPinsRole).toBool())) return;

        const QRect rect(option.rect.right() - starWidth + 4, option.rect.center().y() - 7, 16, 16);
        QIcon(isPinned ? ":/icons/property_inspecting/star_filled.png" : ":/icons/property_inspecting/star.png").paint(painter, rect);
    }

protected:

    virtual void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        if (index.data(PathRole).toString().isEmpty()) return;

        // Keep long names out of the area of the star
        const int available = option->rect.width() - option->decorationSize.width() - starWidth - 12;
        option->text = option->fontMetrics.elidedText(option->text, Qt::ElideMiddle, std::max(available, 0));
    }
};

static void collectPins(const QStandardItem& parent, std::vector<CEGUIProjectItem*>& pins)
{
    for (int i = 0; i < parent.rowCount(); ++i)
    {
        auto item = static_cast<CEGUIProjectItem*>(parent.child(i));
        if (item->getType() == CEGUIProjectItem::Type::File)
            pins.push_back(item);
        else
            collectPins(*item, pins);
    }
}

static std::vector<CEGUIProjectItem*> getPins(const CEGUIProject& project)
{
    std::vector<CEGUIProjectItem*> pins;
    collectPins(*project.invisibleRootItem(), pins);
    return pins;
}

static void collectPinFolders(const QStandardItem& parent, const QString& prefix, std::vector<std::pair<QString, CEGUIProjectItem*>>& folders)
{
    for (int i = 0; i < parent.rowCount(); ++i)
    {
        auto item = static_cast<CEGUIProjectItem*>(parent.child(i));
        if (item->getType() != CEGUIProjectItem::Type::Folder) continue;
        folders.emplace_back(prefix + item->getPath(), item);
        collectPinFolders(*item, prefix + item->getPath() + "/", folders);
    }
}

static void collectFiles(const QDir& directory, const QString& prefix, const QString& suffix, QStringList& files, QStringList& directories)
{
    directories.append(directory.absolutePath());
    const auto entries = directory.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries)
    {
        if (entry.isDir())
        {
            // A linked directory could contain itself
            if (entry.isSymLink() || entry.isJunction()) continue;
            collectFiles(QDir(entry.absoluteFilePath()), prefix + entry.fileName() + "/", suffix, files, directories);
        }
        else if (entry.suffix().compare(suffix, Qt::CaseInsensitive) == 0)
            files.append(prefix + entry.fileName());
    }
}

ProjectManager::ProjectManager(QWidget* parent)
    : QDockWidget("Project Manager", parent)
{
    setObjectName("ProjectManager");

    auto contents = new QWidget(this);
    auto layout = new QVBoxLayout(contents);
    layout->setContentsMargins(9, 4, 9, 9);

    _filterEdit = new QLineEdit(contents);
    _filterEdit->setObjectName("projectFilter");
    _filterEdit->setPlaceholderText("Search project files");
    _filterEdit->setClearButtonEnabled(true);
    layout->addWidget(_filterEdit);

    _tree = new QTreeWidget(contents);
    _tree->setObjectName("projectTree");
    _tree->setHeaderHidden(true);
    _tree->setIconSize(QSize(16, 16));
    _tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    _tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    _tree->setTextElideMode(Qt::ElideMiddle);
    _tree->setItemDelegate(new ProjectTreeDelegate(_tree));
    _tree->setContextMenuPolicy(Qt::CustomContextMenu);
    _tree->viewport()->setAttribute(Qt::WA_Hover);
    _tree->viewport()->installEventFilter(this);
    layout->addWidget(_tree);
    setWidget(contents);

    _watcher = new QFileSystemWatcher(this);
    _rescanTimer = new QTimer(this);
    _rescanTimer->setSingleShot(true);
    _rescanTimer->setInterval(200);
    _rebuildTimer = new QTimer(this);
    _rebuildTimer->setSingleShot(true);
    _rebuildTimer->setInterval(0);

    connect(_watcher, &QFileSystemWatcher::directoryChanged, _rescanTimer, qOverload<>(&QTimer::start));
    connect(_rescanTimer, &QTimer::timeout, this, &ProjectManager::rescan);
    connect(_rebuildTimer, &QTimer::timeout, this, &ProjectManager::rebuildTree);
    connect(_filterEdit, &QLineEdit::textChanged, this, &ProjectManager::rebuildTree);
    connect(_tree, &QWidget::customContextMenuRequested, this, &ProjectManager::showContextMenu);
    connect(_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) { if (_filterEdit->text().isEmpty()) _expanded[item->data(0, KeyRole).toString()] = true; });
    connect(_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) { if (_filterEdit->text().isEmpty()) _expanded[item->data(0, KeyRole).toString()] = false; });

    // Opening a file can rebuild the tree, so wait until the click is handled
    connect(_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item)
    {
        const QString path = item->data(0, PathRole).toString();
        if (QFileInfo(path).isFile()) emit itemOpenRequested(path);
    }, Qt::QueuedConnection);

    setProject(nullptr);
}

void ProjectManager::setProject(CEGUIProject* project)
{
    if (_project) disconnect(_project, nullptr, _rebuildTimer, nullptr);

    if (_project != project)
    {
        _expanded.clear();
        _filterEdit->clear();
    }
    _project = project;
    setEnabled(!!project);

    if (project)
    {
        const auto scheduleRebuild = qOverload<>(&QTimer::start);
        connect(project, &QAbstractItemModel::rowsInserted, _rebuildTimer, scheduleRebuild);
        connect(project, &QAbstractItemModel::rowsRemoved, _rebuildTimer, scheduleRebuild);
        connect(project, &QAbstractItemModel::dataChanged, _rebuildTimer, scheduleRebuild);
    }

    rescan();
}

// Returns the absolute paths of all listed files, pinned files first
QStringList ProjectManager::getFilePaths() const
{
    QStringList paths;
    if (!_project) return paths;

    QSet<QString> keys;
    const auto add = [&paths, &keys](const QString& path)
    {
        const QString key = getPathKey(path);
        if (keys.contains(key)) return;
        keys.insert(key);
        paths.append(path);
    };

    for (const CEGUIProjectItem* pin : getPins(*_project))
        if (QFileInfo(pin->getAbsolutePath()).isFile()) add(pin->getAbsolutePath());
    for (const FileGroup& group : _groups)
        for (const QString& file : group.files)
            add(group.directory + "/" + file);
    return paths;
}

// Reads the resource directories of the project and watches them for changes
void ProjectManager::rescan()
{
    _rescanTimer->stop();
    _groups.clear();

    QStringList directories;
    if (_project)
    {
        const struct { const char* title; const char* resourceGroup; const char* suffix; } types[] =
        {
            { "Layouts", "layouts", "layout" },
            { "Imagesets", "imagesets", "imageset" },
            { "Look'n'Feels", "looknfeels", "looknfeel" },
            { "Schemes", "schemes", "scheme" },
            { "Fonts", "fonts", "font" }
        };
        for (const auto& type : types)
        {
            FileGroup group;
            group.title = type.title;
            group.directory = QDir::cleanPath(_project->getResourceFilePath("", type.resourceGroup));
            if (QFileInfo(group.directory).isDir())
                collectFiles(QDir(group.directory), QString(), type.suffix, group.files, directories);
            _groups.push_back(std::move(group));
        }

        for (const CEGUIProjectItem* pin : getPins(*_project))
        {
            const QString directory = QFileInfo(pin->getAbsolutePath()).absolutePath();
            if (QFileInfo(directory).isDir()) directories.append(directory);
        }
        directories.removeDuplicates();
    }

    const QStringList watched = _watcher->directories();
    const QSet<QString> oldDirectories(watched.cbegin(), watched.cend());
    const QSet<QString> newDirectories(directories.cbegin(), directories.cend());
    const QStringList removed = (oldDirectories - newDirectories).values();
    const QStringList added = (newDirectories - oldDirectories).values();
    if (!removed.isEmpty()) _watcher->removePaths(removed);
    if (!added.isEmpty()) _watcher->addPaths(added);

    rebuildTree();
}

bool ProjectManager::matchesFilter(const QString& fileName) const
{
    return fileName.contains(_filterEdit->text().trimmed(), Qt::CaseInsensitive);
}

static QString getSelectionKey(const QTreeWidgetItem& item)
{
    const QString path = item.data(0, PathRole).toString();
    return path.isEmpty() ? item.data(0, KeyRole).toString() : (item.data(0, InPinsRole).toBool() ? "pin:" : "file:") + path;
}

void ProjectManager::rebuildTree()
{
    _rebuildTimer->stop();

    QSet<QString> selected;
    for (const QTreeWidgetItem* item : _tree->selectedItems())
        selected.insert(getSelectionKey(*item));
    const QString current = _tree->currentItem() ? getSelectionKey(*_tree->currentItem()) : QString();
    const int scrollPos = _tree->verticalScrollBar()->value();

    // Expanding the new items should not be stored as a choice of the user
    const QSignalBlocker blocker(_tree);
    _tree->setUpdatesEnabled(false);
    _tree->clear();
    _pinnedKeys.clear();

    if (_project)
    {
        for (const CEGUIProjectItem* pin : getPins(*_project))
            _pinnedKeys.insert(getPathKey(pin->getAbsolutePath()));

        if (_project->rowCount() > 0)
        {
            auto pins = addFolder(_tree->invisibleRootItem(), "Pinned", pinsKey, true);
            pins->setIcon(0, QIcon(":/icons/property_inspecting/star_filled.png"));
            addPins(*_project->invisibleRootItem(), *pins, pinsKey);
            pins->sortChildren(0, Qt::AscendingOrder);
            if (!pins->childCount()) delete pins;
        }

        for (const FileGroup& group : _groups)
            addFiles(group);
    }

    if (!_tree->topLevelItemCount())
    {
        auto item = new QTreeWidgetItem(_tree, { !_project ? "No project loaded" : _filterEdit->text().isEmpty() ? "No files found" : "No matching files" });
        item->setFlags(Qt::NoItemFlags);
    }

    for (QTreeWidgetItemIterator it(_tree); *it; ++it)
    {
        const QString key = getSelectionKey(**it);
        if (key.isEmpty()) continue;
        if ((*it)->data(0, ExpandedRole).toBool()) (*it)->setExpanded(true);
        if (key == current) _tree->setCurrentItem(*it, 0, QItemSelectionModel::NoUpdate);
        if (selected.contains(key)) (*it)->setSelected(true);
    }

    _tree->setUpdatesEnabled(true);
    _tree->verticalScrollBar()->setValue(scrollPos);
}

QTreeWidgetItem* ProjectManager::addFolder(QTreeWidgetItem* treeParent, const QString& name, const QString& key, bool expanded)
{
    auto item = new ProjectTreeItem(treeParent, QStringList{ name });
    item->setIcon(0, QIcon(":/icons/project_items/folder.png"));
    item->setData(0, KeyRole, key);
    item->setData(0, ExpandedRole, !_filterEdit->text().isEmpty() || _expanded.value(key, expanded));
    return item;
}

static QTreeWidgetItem* addFile(QTreeWidgetItem& treeParent, const QString& path, bool isPinned, bool isInPins)
{
    auto item = new ProjectTreeItem(&treeParent, QStringList{ QFileInfo(path).fileName() });
    item->setIcon(0, CEGUIProjectItem::getFileIcon(path));
    item->setToolTip(0, QDir::toNativeSeparators(path));
    item->setData(0, PathRole, path);
    item->setData(0, PinnedRole, isPinned);
    item->setData(0, InPinsRole, isInPins);
    return item;
}

void ProjectManager::addPins(const QStandardItem& parent, QTreeWidgetItem& treeParent, const QString& parentKey)
{
    for (int i = 0; i < parent.rowCount(); ++i)
    {
        auto pin = static_cast<const CEGUIProjectItem*>(parent.child(i));
        if (pin->getType() == CEGUIProjectItem::Type::Folder)
        {
            const QString key = parentKey + "/" + pin->getPath();
            auto item = addFolder(&treeParent, pin->getPath(), key, true);
            item->setData(0, PinFolderRole, QPersistentModelIndex(pin->index()));
            addPins(*pin, *item, key);
            if (!item->childCount() && !matchesFilter(pin->getPath())) delete item;
            continue;
        }

        const QString path = pin->getAbsolutePath();
        if (!matchesFilter(QFileInfo(path).fileName())) continue;

        auto item = addFile(treeParent, path, true, true);
        if (!QFileInfo(path).isFile())
        {
            item->setForeground(0, palette().brush(QPalette::Disabled, QPalette::Text));
            item->setToolTip(0, "File not found: " + QDir::toNativeSeparators(path));
        }
    }
}

void ProjectManager::addFiles(const FileGroup& group)
{
    QHash<QString, QTreeWidgetItem*> folders;
    for (const QString& file : group.files)
    {
        const auto names = file.split('/');
        if (!matchesFilter(names.back())) continue;

        // The empty path is the group itself
        QString folderPath;
        auto& root = folders[folderPath];
        if (!root)
            root = addFolder(_tree->invisibleRootItem(), group.title, group.title, group.title == "Layouts" || group.title == "Imagesets");
        QTreeWidgetItem* parent = root;
        for (int i = 0; i + 1 < names.size(); ++i)
        {
            folderPath += "/" + names[i];
            auto& folder = folders[folderPath];
            if (!folder) folder = addFolder(parent, names[i], group.title + folderPath, false);
            parent = folder;
        }

        const QString path = group.directory + "/" + file;
        addFile(*parent, path, _pinnedKeys.contains(getPathKey(path)), false);
    }

    if (auto root = folders.value(QString())) root->sortChildren(0, Qt::AscendingOrder);
}

// Handles clicks on the star, so that they neither select nor open the file
bool ProjectManager::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == _tree->viewport() && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick))
    {
        const auto mouseEvent = static_cast<QMouseEvent*>(event);
        const QPoint pos = mouseEvent->position().toPoint();
        const QTreeWidgetItem* item = (mouseEvent->button() == Qt::LeftButton) ? _tree->itemAt(pos) : nullptr;
        if (item && !item->data(0, PathRole).toString().isEmpty() && pos.x() > _tree->visualItemRect(item).right() - starWidth)
        {
            if (event->type() == QEvent::MouseButtonPress)
                setPinned({ item->data(0, PathRole).toString() }, !item->data(0, PinnedRole).toBool());
            return true;
        }
    }
    return QDockWidget::eventFilter(obj, event);
}

void ProjectManager::showContextMenu(const QPoint& pos)
{
    if (!_project) return;

    QStringList paths, pinnedPaths, unpinnedPaths;
    for (const QTreeWidgetItem* item : _tree->selectedItems())
    {
        const QString path = item->data(0, PathRole).toString();
        if (path.isEmpty() || paths.contains(path)) continue;
        paths.append(path);
        (item->data(0, PinnedRole).toBool() ? pinnedPaths : unpinnedPaths).append(path);
    }

    QPersistentModelIndex pinFolder;
    if (auto item = _tree->itemAt(pos)) pinFolder = item->data(0, PinFolderRole).value<QPersistentModelIndex>();
    const auto getPinFolder = [this](const QPersistentModelIndex& index)
    {
        return (_project && index.isValid()) ? static_cast<CEGUIProjectItem*>(_project->itemFromIndex(index)) : nullptr;
    };

    QMenu menu(this);
    if (pinFolder.isValid())
    {
        menu.addAction(QIcon(":/icons/project_management/rename.png"), "Rename Pin Folder...", this, [=]() { if (auto folder = getPinFolder(pinFolder)) renamePinFolder(*folder); });
        menu.addAction(QIcon(":/icons/project_management/remove.png"), "Remove Pin Folder...", this, [=]() { if (auto folder = getPinFolder(pinFolder)) removePinFolder(*folder); });
        menu.addSeparator();
    }
    else if (!paths.isEmpty())
    {
        QStringList existingPaths;
        for (const QString& path : paths)
            if (QFileInfo(path).isFile()) existingPaths.append(path);

        auto open = menu.addAction(QIcon(":/icons/actions/open_file.png"), "Open", this, [=]() { for (const QString& path : existingPaths) emit itemOpenRequested(path); });
        open->setEnabled(!existingPaths.isEmpty());
        menu.addSeparator();

        if (!unpinnedPaths.isEmpty())
            menu.addAction(QIcon(":/icons/property_inspecting/star.png"), "Pin", this, [=]() { setPinned(unpinnedPaths, true); });
        if (!pinnedPaths.isEmpty())
        {
            menu.addAction(QIcon(":/icons/property_inspecting/star_filled.png"), "Unpin", this, [=]() { setPinned(pinnedPaths, false); });

            auto moveMenu = menu.addMenu("Move Pin to");
            moveMenu->addAction("Pinned", this, [=]() { movePins(pinnedPaths, nullptr); });
            std::vector<std::pair<QString, CEGUIProjectItem*>> folders;
            collectPinFolders(*_project->invisibleRootItem(), QString(), folders);
            for (const auto& folder : folders)
            {
                const QPersistentModelIndex index(folder.second->index());
                moveMenu->addAction(QIcon(":/icons/project_items/folder.png"), QString(folder.first).replace("&", "&&"), this,
                                    [=]() { if (auto target = getPinFolder(index)) movePins(pinnedPaths, target); });
            }
            moveMenu->addSeparator();
            moveMenu->addAction(QIcon(":/icons/project_management/create_folder.png"), "New Pin Folder...", this,
                                [=]() { if (auto target = createPinFolder()) movePins(pinnedPaths, target); });
        }
        menu.addSeparator();

        auto rename = menu.addAction(QIcon(":/icons/project_management/rename.png"), "Rename File on Disk...", this, [=]() { renameFile(paths.front()); });
        rename->setEnabled(paths.size() == 1 && existingPaths.size() == 1);
        auto show = menu.addAction("Open Containing Folder", this, [=]() { Utils::showInGraphicalShell(paths.front()); });
        show->setEnabled(paths.size() == 1 && existingPaths.size() == 1);
        menu.addSeparator();
    }
    menu.addAction(QIcon(":/icons/project_management/add_existing_file.png"), "Pin Other Files...", this, &ProjectManager::pinOtherFiles);

    menu.exec(_tree->viewport()->mapToGlobal(pos));
}

void ProjectManager::setPinned(const QStringList& paths, bool pinned)
{
    if (!_project) return;

    for (const QString& path : paths)
    {
        const QString key = getPathKey(path);
        std::vector<CEGUIProjectItem*> pins;
        for (CEGUIProjectItem* pin : getPins(*_project))
            if (getPathKey(pin->getAbsolutePath()) == key) pins.push_back(pin);

        if (pinned && pins.empty())
        {
            auto item = new CEGUIProjectItem(_project);
            item->setType(CEGUIProjectItem::Type::File);
            item->setPath(_project->getRelativePathOf(path));
            _project->appendRow(item);
        }
        else if (!pinned)
        {
            for (CEGUIProjectItem* pin : pins)
                _project->removeRow(pin->row(), pin->index().parent());
            _project->setModified();
        }
    }

    // The directories of the pins are watched too
    _rescanTimer->start();
}

void ProjectManager::pinOtherFiles()
{
    if (_project)
        setPinned(QFileDialog::getOpenFileNames(this, "Select files to pin", _project->getAbsolutePathOf("")), true);
}

// Moves the pins into the folder, or to the top level without a folder
void ProjectManager::movePins(const QStringList& paths, CEGUIProjectItem* folder)
{
    if (!_project) return;

    QStandardItem* target = folder ? folder : _project->invisibleRootItem();
    for (const QString& path : paths)
    {
        const QString key = getPathKey(path);
        for (CEGUIProjectItem* pin : getPins(*_project))
        {
            if (getPathKey(pin->getAbsolutePath()) != key) continue;
            QStandardItem* parent = pin->parent() ? pin->parent() : _project->invisibleRootItem();
            if (parent != target) target->appendRow(parent->takeRow(pin->row()));
        }
    }
    _project->setModified();
}

void ProjectManager::renameFile(const QString& path)
{
    if (!_project) return;

    if (_isFileOpen && _isFileOpen(path))
    {
        QMessageBox::information(this, "File is open", "Close the file before renaming it.");
        return;
    }

    const QFileInfo info(path);
    bool ok = false;
    QString name = QInputDialog::getText(this, "Rename file on disk", "New name (references in other files are not changed)",
                                         QLineEdit::Normal, info.completeBaseName(), &ok).trimmed();
    const QString suffix = "." + info.suffix();
    if (name.endsWith(suffix, Qt::CaseInsensitive)) name.chop(suffix.size());
    if (!ok || name.isEmpty() || name == info.completeBaseName()) return;

    const QString newPath = info.dir().filePath(name + suffix);
    const bool isSameFile = getPathKey(newPath) == getPathKey(path); // Only the case changes
    if (name.contains('/') || name.contains('\\') || (!isSameFile && QFileInfo::exists(newPath)) || !QFile::rename(path, newPath))
    {
        QMessageBox::warning(this, "Can't rename!", QString("Renaming '%1' to '%2' failed. The name may be invalid or already used.").arg(info.fileName(), name + suffix));
        return;
    }

    const QString key = getPathKey(path);
    for (CEGUIProjectItem* pin : getPins(*_project))
        if (getPathKey(pin->getAbsolutePath()) == key) pin->setPath(_project->getRelativePathOf(newPath));
    rescan();
}

CEGUIProjectItem* ProjectManager::createPinFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New pin folder", "Name (only used in the project file)", QLineEdit::Normal, "New folder", &ok).trimmed();
    if (!ok || name.isEmpty() || !_project) return nullptr;

    auto folder = new CEGUIProjectItem(_project);
    folder->setType(CEGUIProjectItem::Type::Folder);
    folder->setPath(name);
    _project->appendRow(folder);
    return folder;
}

void ProjectManager::renamePinFolder(CEGUIProjectItem& folder)
{
    const QPersistentModelIndex index(folder.index());
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rename pin folder", "New name (only used in the project file)", QLineEdit::Normal, folder.getPath(), &ok).trimmed();
    if (ok && !name.isEmpty() && index.isValid()) folder.setPath(name);
}

void ProjectManager::removePinFolder(CEGUIProjectItem& folder)
{
    const QPersistentModelIndex index(folder.index());
    if (folder.rowCount() > 0 &&
        QMessageBox::question(this, "Remove pin folder?", "Remove the folder '" + folder.getPath() + "' and the pins in it? The files are not deleted.",
                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    if (!index.isValid() || !_project) return;

    _project->removeRow(index.row(), index.parent());
    _project->setModified();
}
