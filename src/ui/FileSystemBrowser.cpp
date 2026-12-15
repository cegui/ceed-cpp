#include "src/ui/FileSystemBrowser.h"
#include "ui_FileSystemBrowser.h"
#include "src/cegui/CEGUIManager.h"
#include "src/cegui/CEGUIProject.h"
#include "src/ui/MainWindow.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include "src/util/Utils.h"
#include "src/editors/EditorBase.h"
#include <qaction.h>
#include <qclipboard.h>
#include <qmenu.h>
#include <qevent.h>

FileSystemBrowser::FileSystemBrowser(QWidget *parent) :
    QDockWidget(parent),
    ui(new Ui::FileSystemBrowser)
{
    ui->setupUi(this);

    model.setReadOnly(true);

    auto view = findChild<QListView*>("view");
    view->setModel(&model);

    // Set to project directory if project open, otherwise to user's home
    if (CEGUIManager::Instance().isProjectLoaded())
        setDirectory(CEGUIManager::Instance().getCurrentProject()->getAbsolutePathOf(""));
    else
        setDirectory(QDir::homePath());

    setupContextMenu();
}

FileSystemBrowser::~FileSystemBrowser()
{
    delete ui;
}

void FileSystemBrowser::setupContextMenu()
{
    setContextMenuPolicy(Qt::DefaultContextMenu);

    actionCopyName = new QAction("Copy Name", this);
    connect(actionCopyName, &QAction::triggered, this, &FileSystemBrowser::copyNameForSelection);

    actionCopyRelativePath = new QAction("Copy Relative Path", this);
    connect(actionCopyRelativePath, &QAction::triggered, this, &FileSystemBrowser::copyRelativePathForSelection);

    actionCopyFullPath = new QAction("Copy Full Path", this);
    connect(actionCopyFullPath, &QAction::triggered, this, &FileSystemBrowser::copyFullPathForSelection);

    actionOpenContainingFolder = new QAction("Open Containing Folder", this);
    actionOpenContainingFolder->setToolTip("Opens a file folder in an OS file manager");
    actionOpenContainingFolder->setStatusTip("Opens a file folder in an OS file manager");
    connect(actionOpenContainingFolder, &QAction::triggered, this, &FileSystemBrowser::openContainingFolderForSelection);

    contextMenu = new QMenu(this);
    contextMenu->addAction(actionCopyName);
    contextMenu->addAction(actionCopyRelativePath);
    contextMenu->addAction(actionCopyFullPath);
    contextMenu->addSeparator();
    contextMenu->addAction(actionOpenContainingFolder);
}

void FileSystemBrowser::contextMenuEvent(QContextMenuEvent* event)
{
    if (!contextMenu) return;

    const bool hasSelection = !ui->view->selectionModel()->selectedIndexes().empty();
    actionCopyName->setEnabled(hasSelection);
    actionCopyRelativePath->setEnabled(hasSelection && CEGUIManager::Instance().isProjectLoaded());
    actionCopyFullPath->setEnabled(hasSelection);
    actionOpenContainingFolder->setEnabled(hasSelection);

    contextMenu->exec(event->globalPos());
}

void FileSystemBrowser::copyNameForSelection()
{
    QStringList names;
    for (const auto& modelIndex : ui->view->selectionModel()->selectedIndexes())
        names.append(modelIndex.data().toString());
    if (!names.isEmpty())
        QApplication::clipboard()->setText(names.join('\n'));
}

void FileSystemBrowser::copyRelativePathForSelection()
{
    auto* project = CEGUIManager::Instance().getCurrentProject();
    if (!project) return;

    QStringList paths;
    for (const auto& modelIndex : ui->view->selectionModel()->selectedIndexes())
    {
        const QString absolutePath = QDir::cleanPath(QDir(directory).filePath(modelIndex.data().toString()));
        paths.append(QDir::cleanPath(project->getRelativePathOf(absolutePath)));
    }
    if (!paths.isEmpty())
        QApplication::clipboard()->setText(paths.join('\n'));
}

void FileSystemBrowser::copyFullPathForSelection()
{
    const bool nativeSeparators = qobject_cast<Application*>(qApp)->getSettings()->getEntryValue("global/app/copy_path_os_separators").toBool();
    QStringList paths;
    for (const auto& modelIndex : ui->view->selectionModel()->selectedIndexes())
    {
        QString absolutePath = QDir::cleanPath(QDir(directory).filePath(modelIndex.data().toString()));
        if (nativeSeparators)
            absolutePath = QDir::toNativeSeparators(absolutePath);
        paths.append(absolutePath);
    }
    if (!paths.isEmpty())
        QApplication::clipboard()->setText(paths.join('\n'));
}

void FileSystemBrowser::openContainingFolderForSelection()
{
    auto selection = ui->view->selectionModel()->selectedIndexes();
    for (auto modelIndex : selection)
    {
        QString childPath = modelIndex.data().toString();
        QString absolutePath = QDir::cleanPath(QDir(directory).filePath(childPath));
        Utils::showInGraphicalShell(absolutePath);
    }
}

// Sets the browser to view given directory
void FileSystemBrowser::setDirectory(const QString& dir)
{
    QString absDir = QDir(dir).absolutePath();

    if (!QFileInfo(absDir).isDir()) return;

    directory = absDir;

    model.setRootPath(directory);

    auto view = findChild<QListView*>("view");
    view->setRootIndex(model.index(directory));

    // Add the path to pathBox and select it
    //
    // If the path already exists in the pathBox, remove it and
    // add it to the top.
    // Path comparisons are done case-sensitive because there's
    // no true way to tell if the path is on a case-sensitive
    // file system or not, apart from creating a (temp) file
    // on that file system (and this can't be done once at start-up
    // because the user may have and use multiple file systems).
    auto pathBox = findChild<QComboBox*>("pathBox");
    int existingIndex = pathBox->findText(directory);
    pathBox->blockSignals(true);
    if (existingIndex >= 0)
        pathBox->removeItem(existingIndex);
    pathBox->insertItem(0, directory);
    pathBox->setCurrentIndex(0);
    pathBox->blockSignals(false);
}

QToolButton* FileSystemBrowser::activeFileDirectoryButton() const
{
    return ui->activeFileDirectoryButton;
}

QToolButton* FileSystemBrowser::projectDirectoryButton() const
{
    return ui->projectDirectoryButton;
}

// Slot that gets triggered whenever user double clicks anything in the filesystem view
void FileSystemBrowser::on_view_doubleClicked(const QModelIndex& index)
{
    QString childPath = index.data().toString();
    QString absolutePath = QDir::cleanPath(QDir(directory).filePath(childPath));

    if (QFileInfo(absolutePath).isDir())
        setDirectory(absolutePath);
    else
        emit fileOpenRequested(absolutePath);
}

void FileSystemBrowser::on_parentDirectoryButton_pressed()
{
    setDirectory(QFileInfo(directory).dir().path());
}

void FileSystemBrowser::on_projectDirectoryButton_pressed()
{
    if (CEGUIManager::Instance().isProjectLoaded())
        setDirectory(CEGUIManager::Instance().getCurrentProject()->getAbsolutePathOf(""));
}

void FileSystemBrowser::on_homeDirectoryButton_pressed()
{
    setDirectory(QDir::homePath());
}

void FileSystemBrowser::on_activeFileDirectoryButton_pressed()
{
    auto mainWnd = qobject_cast<MainWindow*>(parentWidget());
    if (!mainWnd || !mainWnd->getCurrentEditor()) return;

    QString filePath = mainWnd->getCurrentEditor()->getFilePath();

    setDirectory(QFileInfo(filePath).path());

    // Select the active file
    auto modelIndex = model.index(filePath);
    if (modelIndex.isValid())
        ui->view->setCurrentIndex(modelIndex);
}

// Slot that gets triggered whenever the user selects an path from the list
// or enters a new path and hits enter
void FileSystemBrowser::on_pathBox_currentIndexChanged(int index)
{
    if (index < 0) return;

    // Normally this should be a simple:
    //   self.setDirectory(self.pathBox.currentText())
    // However, when the user edits the text and hits enter, their text
    // is automatically appended to the list of items and this signal
    // is fired. This is fine except that the text may not be a valid
    // directory (typo) and then the pathBox becomes poluted with junk
    // entries.
    // To solve all this, we get the new text, remove the item and then
    // call set directory which will validate and then add the path
    // to the list.
    // The alternative would be to prevent the editted text from being
    // automatically inserted (InsertPolicy(QComboBox::NoInsert)) but
    // then we need custom keyPress handling to detect the enter key
    // press etc (editTextChanged is fired on every keyPress!).
    auto pathBox = findChild<QComboBox*>("pathBox");
    QString newPath = pathBox->currentText();
    pathBox->blockSignals(true);
    pathBox->removeItem(index);
    pathBox->blockSignals(false);
    setDirectory(newPath);
}
