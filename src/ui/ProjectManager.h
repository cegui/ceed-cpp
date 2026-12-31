#ifndef PROJECTMANAGER_H
#define PROJECTMANAGER_H

#include <QDockWidget>
#include <qhash.h>
#include <qset.h>
#include <functional>
#include <vector>

// Lists the files from the resource directories of the project, with the pinned files on top.
// The pins are the items of CEGUIProject and are saved in the project file.

class CEGUIProject;
class CEGUIProjectItem;
class QFileSystemWatcher;
class QLineEdit;
class QStandardItem;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

class ProjectManager : public QDockWidget
{
    Q_OBJECT

public:

    explicit ProjectManager(QWidget* parent = nullptr);

    void setProject(CEGUIProject* project = nullptr);
    void setFileOpenCheck(std::function<bool(const QString&)> check) { _isFileOpen = std::move(check); }

    QStringList getFilePaths() const;

public slots:

    void rescan();

signals:

    void itemOpenRequested(const QString& name);

protected:

    virtual bool eventFilter(QObject* obj, QEvent* event) override;

private:

    struct FileGroup
    {
        QString title;
        QString directory;
        QStringList files; // Relative to the directory
    };

    void rebuildTree();
    void addPins(const QStandardItem& parent, QTreeWidgetItem& treeParent, const QString& parentKey);
    void addFiles(const FileGroup& group);
    QTreeWidgetItem* addFolder(QTreeWidgetItem* treeParent, const QString& name, const QString& key, bool expanded);
    bool matchesFilter(const QString& fileName) const;

    void showContextMenu(const QPoint& pos);
    void setPinned(const QStringList& paths, bool pinned);
    void pinOtherFiles();
    void movePins(const QStringList& paths, CEGUIProjectItem* folder);
    void renameFile(const QString& path);
    void renamePinFolder(CEGUIProjectItem& folder);
    void removePinFolder(CEGUIProjectItem& folder);
    CEGUIProjectItem* createPinFolder();

    CEGUIProject* _project = nullptr;
    QLineEdit* _filterEdit = nullptr;
    QTreeWidget* _tree = nullptr;
    QFileSystemWatcher* _watcher = nullptr;
    QTimer* _rescanTimer = nullptr;
    QTimer* _rebuildTimer = nullptr;
    std::vector<FileGroup> _groups;
    QSet<QString> _pinnedKeys;
    QHash<QString, bool> _expanded; // By the key of the folder, only those changed by the user
    std::function<bool(const QString&)> _isFileOpen;
};

#endif // PROJECTMANAGER_H
