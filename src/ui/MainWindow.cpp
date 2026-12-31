#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "qtoolbar.h"
#include "qtoolbutton.h"
#include "qpushbutton.h"
#include "qfiledialog.h"
#include "qmessagebox.h"
#include "qdesktopservices.h"
#include "qtabbar.h"
#include "qsettings.h"
#include "qevent.h"
#include "qundostack.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include "src/util/SettingsEntry.h"
#include "src/util/RecentlyUsed.h"
#include "src/util/Utils.h"
#include "src/cegui/CEGUIManager.h"
#include "src/cegui/CEGUIProject.h"
#include "src/editors/NoEditor.h"
#include "src/editors/TextEditor.h"
#include "src/editors/BitmapEditor.h"
#include "src/editors/layout/LayoutEditor.h"
#include "src/editors/imageset/ImagesetEditor.h"
#include "src/editors/looknfeel/LookNFeelEditor.h"
#include "src/editors/anim/AnimationEditor.h"
#include "src/ui/dialogs/AboutDialog.h"
#include "src/ui/dialogs/LicenseDialog.h"
#include "src/ui/dialogs/NewProjectDialog.h"
#include "src/ui/dialogs/ProjectSettingsDialog.h"
#include "src/ui/dialogs/MultiplePossibleFactoriesDialog.h"
#include "src/ui/dialogs/SettingsDialog.h"
#include "src/ui/CommandPalette.h"
#include "src/ui/StartPage.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/ui/layout/PropertyPanel.h"
#include "src/ui/CEGUIGraphicsView.h"
#include "src/editors/layout/LayoutVisualMode.h"
#include "src/ui/ProjectManager.h"
#include "src/ui/FileSystemBrowser.h"
#include "src/ui/UndoViewer.h"
#include "QtnProperty/PropertyWidget.h"
#include <qclipboard.h>
#include <qlabel.h>
#include <qmenubar.h>
#include <qpointer.h>

// TODO: here for now, move to more appropriate place once it is created
#include "QtnProperty/PropertyView.h"
#include <qtimer.h>

// FIXME QTBUG: Qt 5.13.0 text rendering in OpenGL breaks on QOpenGLWidget delete
#include <qopenglwidget.h>
// FIXME: read-only QLineEdit passes by Backspace and Delete, so shortcuts work when they must not
// https://bugreports.qt.io/browse/QTBUG-89138
#include <qlineedit.h>

// Ignores saved panel layouts from other workspace versions
constexpr int workspaceVersion = 2;

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{
    settingsDialog = new SettingsDialog(this);

    // Register factories

    editorFactories.push_back(std::make_unique<TextEditorFactory>());
    editorFactories.push_back(std::make_unique<BitmapEditorFactory>());
    editorFactories.push_back(std::make_unique<LayoutEditorFactory>());
    editorFactories.push_back(std::make_unique<ImagesetEditorFactory>());
    editorFactories.push_back(std::make_unique<LookNFeelEditorFactory>());
    editorFactories.push_back(std::make_unique<AnimationEditorFactory>());

    // Register file types from factories as filters

    QStringList allExt;
    for (const auto& factory : editorFactories)
    {
        QStringList ext = factory->getFileExtensions();
        QString filter = QString("%1 files (%2)").arg(factory->getFileTypesDescription(), "*." + ext.join(" *."));
        editorFactoryFileFilters.append(filter);

        allExt.append(ext);
    }

    editorFactoryFileFilters.insert(0, "All known files (*." + allExt.join(" *.") + ")");
    editorFactoryFileFilters.insert(1, "All files (*)");

    // Setup UI

    ui->setupUi(this);

    setWindowTitle(windowTitle() + " " + qApp->applicationVersion());
    _title = windowTitle();

    ui->tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tabs->tabBar(), SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(slot_tabBarCustomContextMenuRequested(QPoint)));

    projectManager = new ProjectManager(this);
    connect(projectManager, &ProjectManager::itemOpenRequested, this, &MainWindow::openEditorTab);
    projectManager->setFileOpenCheck([this](const QString& path)
    {
        if (path.isEmpty()) return false;
        const QFileInfo target(path);
        return std::any_of(activeEditors.begin(), activeEditors.end(), [&path, &target](const EditorBasePtr& editor)
        {
            const QString editorPath = editor->getFilePath();
            if (editorPath.isEmpty()) return false;
            if (QDir::cleanPath(editorPath) == QDir::cleanPath(path)) return true;
            const QFileInfo info(editorPath);
            return target.exists() && info.exists() && info == target;
        });
    });

    fsBrowser = new FileSystemBrowser(this);
    connect(fsBrowser, &FileSystemBrowser::fileOpenRequested, this, &MainWindow::openEditorTab);

    propertyDockWidget = new QDockWidget("Properties", this);
    propertyDockWidget->setObjectName("Property dock widget");
    propertyDockWidget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum); // Make the dock take as much space as it can vertically
    _propertyPanel = new PropertyPanel();
    propertyDockWidget->setWidget(_propertyPanel);
    propertyDockWidget->setVisible(false);
    addDockWidget(Qt::DockWidgetArea::RightDockWidgetArea, propertyDockWidget);

    undoViewer = new UndoViewer(this);

    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    setupToolbars();
    placeDefaultDocks();

    _startPage = new StartPage({ ui->actionOpenProject, ui->actionNewProject, ui->actionOpenFile }, this);
    ui->verticalLayout_3->addWidget(_startPage);
    connect(_startPage, &StartPage::projectRequested, this, &MainWindow::openRecentProject);
    connect(_startPage, &StartPage::fileRequested, this, &MainWindow::openRecentFile);

    // Setup dynamic menus

    recentlyUsedProjects = new RecentlyUsedMenuEntry("Projects", this);
    recentlyUsedProjects->setParentMenu(ui->menuRecentProjects);
    connect(recentlyUsedProjects, &RecentlyUsed::triggered, this, &MainWindow::openRecentProject);
    recentlyUsedFiles = new RecentlyUsedMenuEntry("Files", this);
    recentlyUsedFiles->setParentMenu(ui->menuRecentFiles);
    connect(recentlyUsedFiles, &RecentlyUsed::triggered, this, &MainWindow::openRecentFile);

    connect(ui->menu_View, &QMenu::aboutToShow, [this]()
    {
        // Create default main window's popup with a list of all docks & toolbars
        docsToolbarsMenu = QMainWindow::createPopupMenu();
        docsToolbarsMenu->setTitle("&Docks && Toolbars");
        ui->menu_View->insertMenu(ui->actionStatusbar, docsToolbarsMenu);
    });
    connect(ui->menu_View, &QMenu::aboutToHide, this, [this]()
    {
        if (!docsToolbarsMenu) return;
        ui->menu_View->removeAction(docsToolbarsMenu->menuAction());
        docsToolbarsMenu->deleteLater();
        docsToolbarsMenu = nullptr;
    });

    // Menu for the current editor
    ui->menuEditor->menuAction()->setVisible(false);

    connect(ui->menuTabs, &QMenu::aboutToShow, [this]()
    {
        tabsMenuSeparator = ui->menuTabs->addSeparator();

        // The items are taken from the 'self.tabEditors' list which always has the order
        // by which the files were opened (not the order of the tabs in the tab bar).
        // This is a feature, maintains the same mnemonic even if a tab is moved.
        int counter = 1;
        for (auto&& editor : activeEditors)
        {
            QString name = editor->getFilePath();

            // Trim if too long, for the first 10 tabs add mnemonic (1 to 9, then 0).
            // TODO: the next few lines are basically the same as the code in recentlyused.
            // Refactor so both places use the same (generic) code.
            if (name.length() > 40)
                name = "..." + name.right(37);
            if (counter <= 10)
                name = QString("&%1. %2").arg(counter % 10).arg(name);
            ++counter;

            QAction* action = new QAction(name, ui->menuTabs);
            action->setData(editor->getFilePath());
            ui->menuTabs->addAction(action);

            connect(action, &QAction::triggered, [this, action]()
            {
                activateEditorTabByFilePath(action->data().toString());
            });
        }
    });
    connect(ui->menuTabs, &QMenu::aboutToHide, this, [this]()
    {
        int index = ui->menuTabs->actions().indexOf(tabsMenuSeparator);
        assert(index >= 0);
        while (ui->menuTabs->actions().size() > index)
        {
            QAction* action = ui->menuTabs->actions().back();
            ui->menuTabs->removeAction(action);
            action->deleteLater();
        }
        tabsMenuSeparator = nullptr;
    });

    updateStartPage();

    // Restore geometry and state of this window from QSettings

    auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();

    const bool statusBarVisible = settings->value("window-statusbar", true).toBool();
    statusBar()->setVisible(statusBarVisible);
    ui->actionStatusbar->setChecked(statusBarVisible);

    _statusBarLabel = new QLabel(statusBar());
    _statusBarLabel->setTextFormat(Qt::RichText); // FIXME QTBUG 5.15.2: non-rich text in a status bar on Win10 is broken when drag&drop
    _statusBarLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // Long messages should not widen the window
    statusBar()->addWidget(_statusBarLabel, 1);

    if (settings->contains("window-geometry"))
        restoreGeometry(settings->value("window-geometry").toByteArray());
    if (settings->contains("window-state"))
        restoreState(settings->value("window-state").toByteArray(), workspaceVersion);

    installEventFilter(this); // See eventFilter below
}

MainWindow::~MainWindow()
{
    // Remaining editors use the UI and the OpenGL widget pool, so destroy them first
    disconnect(ui->tabs, nullptr, this, nullptr);
    on_tabs_currentChanged(-1);
    activeEditors.clear();

    delete ui;
}

// FIXME: read-only QLineEdit passes by Backspace and Delete, so shortcuts work when they must not
// https://bugreports.qt.io/browse/QTBUG-89138
bool MainWindow::eventFilter(QObject* obj, QEvent* ev)
{
    if (auto edit = dynamic_cast<QLineEdit*>(qApp->focusWidget()))
    {
        if (edit->isReadOnly() && ev->type() == QEvent::ShortcutOverride)
        {
            ev->accept();
            return true;
        }
    }

    return QMainWindow::eventFilter(obj, ev);
}

// FIXME QTBUG: Qt 5.13.0 text rendering in OpenGL breaks on QOpenGLWidget delete
QWidget* MainWindow::allocateOpenGLWidget()
{
    if (!_oglPool.empty())
    {
        auto ret = _oglPool.back();
        _oglPool.pop_back();
        return ret;
    }

    return new QOpenGLWidget();
}

// FIXME QTBUG: Qt 5.13.0 text rendering in OpenGL breaks on QOpenGLWidget delete
void MainWindow::freeOpenGLWidget(QWidget* widget)
{
    widget->setParent(this);
    _oglPool.push_back(widget);
}

QMenu *MainWindow::getEditorMenu() const
{
    return ui->menuEditor;
}

void MainWindow::setEditorMenuEnabled(bool enabled)
{
    ui->menuEditor->menuAction()->setEnabled(enabled);
}

void MainWindow::setupToolbars()
{
    setupToolbar(ui->toolBarStandard);
    setupToolbar(ui->toolBarEdit);
    setupToolbar(ui->toolBarView);
    setupToolbar(ui->toolBarProject);

    // FIXME: here until I manage to create menu toolbutton in Qt Creator
    QToolBar* toolbar = ui->toolBarStandard;
    QToolButton* newMenuBtn = new QToolButton(this);
    newMenuBtn->setText("New");
    newMenuBtn->setToolTip("New file");
    newMenuBtn->setIcon(QIcon(":/icons/actions/new_file.png"));
    newMenuBtn->setPopupMode(QToolButton::InstantPopup);
    newMenuBtn->setMenu(ui->menu_New);

    QAction* before = toolbar->actions().empty() ? nullptr : toolbar->actions().front();
    toolbar->insertWidget(before, newMenuBtn);

    // The menubutton does not resize its icon correctly unless we tell it to do so
    connect(toolbar, &QToolBar::iconSizeChanged, newMenuBtn, &QToolButton::setIconSize);
}

void MainWindow::setupToolbar(QToolBar* toolBar)
{
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();
    auto tbIconSizeEntry = settings->getEntry("global/ui/toolbar_icon_size");
    assert(tbIconSizeEntry);

    const int iconSize = std::max(16, tbIconSizeEntry->value().toInt());
    toolBar->setIconSize(QSize(iconSize, iconSize));

    connect(tbIconSizeEntry, &SettingsEntry::valueChanged, toolBar, [toolBar](const QVariant& newValue)
    {
        const int iconSize = std::max(16, newValue.toInt());
        toolBar->setIconSize(QSize(iconSize, iconSize));
    });
}

QToolBar* MainWindow::createToolbar(const QString& name)
{
    QToolBar* toolBar = addToolBar(name);
    toolBar->setObjectName(name + " toolbar");
    setupToolbar(toolBar);
    return toolBar;
}

QToolBar* MainWindow::getToolbar(const QString& name) const
{
    return findChild<QToolBar*>(name + " toolbar");
}

void MainWindow::saveEditorWorkspace(const QString& editorType)
{
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
    settings->setValue("workspace/" + editorType, saveState(workspaceVersion));
}

void MainWindow::restoreEditorWorkspace(const QString& editorType)
{
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
    const QString key = "workspace/" + editorType;
    if (settings->contains(key) && restoreState(settings->value(key).toByteArray(), workspaceVersion)) return;

    // Defers dock sizing until the newly added docks receive their initial layout
    QTimer::singleShot(0, this, &MainWindow::setDefaultDockSizes);
}

void MainWindow::placeDefaultDocks()
{
    for (QToolBar* toolBar : { ui->toolBarStandard, ui->toolBarEdit, ui->toolBarView, ui->toolBarProject })
    {
        addToolBar(Qt::TopToolBarArea, toolBar);
        toolBar->show();
    }

    for (QDockWidget* dock : std::initializer_list<QDockWidget*>{ projectManager, fsBrowser, undoViewer })
    {
        dock->setFloating(false);
        addDockWidget(Qt::LeftDockWidgetArea, dock);
        dock->setVisible(dock != undoViewer);
    }
    tabifyDockWidget(projectManager, fsBrowser);
    tabifyDockWidget(fsBrowser, undoViewer);
    projectManager->raise();
}

void MainWindow::setDefaultDockSizes()
{
    QList<QDockWidget*> docks, leftDocks;
    QList<int> widths, heights;
    for (QDockWidget* dock : findChildren<QDockWidget*>(Qt::FindDirectChildrenOnly))
    {
        if (dock->isHidden() || dock->isFloating()) continue;

        const auto area = dockWidgetArea(dock);
        if (area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea) continue;

        docks.append(dock);
        widths.append((area == Qt::RightDockWidgetArea) ? 380 : 290);
        if (area == Qt::LeftDockWidgetArea)
        {
            leftDocks.append(dock);
            heights.append((dock == projectManager || dock == fsBrowser) ? 300 : 500);
        }
    }
    resizeDocks(docks, widths, Qt::Horizontal);
    resizeDocks(leftDocks, heights, Qt::Vertical);
}

void MainWindow::on_actionResetWorkspace_triggered()
{
    ui->actionHidePanels->setChecked(false);
    qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->remove("workspace");

    placeDefaultDocks();
    if (currentEditor) currentEditor->placeDocks(*this);
    QTimer::singleShot(0, this, &MainWindow::setDefaultDockSizes);
}

void MainWindow::on_actionHidePanels_toggled(bool isChecked)
{
    setPanelsHidden(isChecked);
}

void MainWindow::setPanelsHidden(bool hidden)
{
    if (hidden == !_stateBeforeHidingPanels.isEmpty()) return;

    if (hidden)
    {
        _stateBeforeHidingPanels = saveState(workspaceVersion);
        const auto docks = findChildren<QDockWidget*>(Qt::FindDirectChildrenOnly);
        for (QDockWidget* dock : docks)
            dock->hide();
    }
    else
    {
        restoreState(_stateBeforeHidingPanels, workspaceVersion);
        _stateBeforeHidingPanels.clear();
    }
}

QtnPropertyWidget* MainWindow::getPropertyWidget() const
{
    return _propertyPanel->getPropertyWidget();
}

void MainWindow::setStatusMessage(const QString& msg)
{
    _statusBarLabel->setText(msg);
    _statusBarLabel->setToolTip(msg);
}

QAction* MainWindow::getActionCut() const
{
    return ui->actionCut;
}

QAction* MainWindow::getActionCopy() const
{
    return ui->actionCopy;
}

QAction* MainWindow::getActionPaste() const
{
    return ui->actionPaste;
}

QAction* MainWindow::getActionDuplicate() const
{
    return ui->actionDuplicate;
}

QAction* MainWindow::getActionDeleteSelected() const
{
    return ui->actionDelete;
}

QAction* MainWindow::getActionZoomIn() const
{
    return ui->actionZoomIn;
}

QAction* MainWindow::getActionZoomOut() const
{
    return ui->actionZoomOut;
}

QAction* MainWindow::getActionZoomReset() const
{
    return ui->actionZoomReset;
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!on_actionQuit_triggered())
        event->ignore();
    else
        event->accept();
}

// Safely quits the editor, prompting user to save changes to files and to the project.
// If user pressed cancel on any save dialog, we cancel the whole quit operation!
bool MainWindow::on_actionQuit_triggered()
{
    // Request to save changes for all modified tabs, but don't close them yet
    for (auto&& editor : activeEditors)
        if (!editor->confirmClosing()) return false;

    // Close the project, remembering IDE state for restoring at the next session
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
    if (auto currProject = CEGUIManager::Instance().getCurrentProject())
    {
        settings->setValue("lastProject", currProject->filePath);
        if (!on_actionCloseProject_triggered()) return false;
    }
    else
    {
        settings->remove("lastProject");
    }

    // Close all remaining project-independent tabs
    on_actionCloseAllTabs_triggered();
    if (ui->tabs->count() > 0) return false;

    // Save geometry and state of this window to QSettings
    setPanelsHidden(false);
    settings->setValue("window-geometry", saveGeometry());
    settings->setValue("window-state", saveState(workspaceVersion));

    QApplication::quit();

    return true;
}

void MainWindow::updateProjectDependentUI(CEGUIProject* newProject)
{
    const bool isProjectLoaded = !!newProject;

    projectManager->setProject(newProject);

    if (isProjectLoaded)
    {
        recentlyUsedProjects->addRecentlyUsed(newProject->filePath);

        // TODO: Maybe this could be configurable?
        auto baseDir = newProject->getAbsolutePathOf("");
        if (QFileInfo(baseDir).isDir())
            fsBrowser->setDirectory(baseDir);

        setWindowTitle(QString("%1 - %2").arg(newProject->getName(), _title));
    }
    else
    {
        // Since we are unloading the project and potentially nuking resources of it we
        // should unload all tabs that rely on it to prevent segfaults and other nasty phenomena
        const bool allProjectTabsClosed = closeAllTabsRequiringProject();
        assert(allProjectTabsClosed); (void)allProjectTabsClosed;

        fsBrowser->setDirectory(QDir::homePath());

        setWindowTitle(_title);
    }

    fsBrowser->projectDirectoryButton()->setEnabled(isProjectLoaded);

    ui->actionSaveProject->setEnabled(isProjectLoaded);
    ui->actionCloseProject->setEnabled(isProjectLoaded);
    ui->actionProjectSettings->setEnabled(isProjectLoaded);
    ui->actionReloadResources->setEnabled(isProjectLoaded);

    _startPage->setLoadedProject(isProjectLoaded ? newProject->filePath : QString());
    updateStartPage();
}

void MainWindow::updateStartPage()
{
    const bool isEmpty = (ui->tabs->count() == 0);
    ui->tabs->setVisible(!isEmpty);
    _startPage->setVisible(isEmpty);
    if (!isEmpty) return;

    QStringList projects;
    recentlyUsedProjects->getRecentlyUsed(projects);
    QStringList files;
    recentlyUsedFiles->getRecentlyUsed(files);
    _startPage->setRecent(projects, files);
}

static void collectMenuCommands(const QWidget& menu, const QString& prefix, std::vector<CommandPalette::Command>& commands)
{
    const auto actions = menu.actions();
    for (QAction* action : actions)
    {
        if (action->isSeparator() || !action->isEnabled() || !action->isVisible()) continue;

        QString text = action->text();
        text.replace("&&", "\n").remove('&').replace('\n', '&');

        if (action->menu())
        {
            // Names in submenus like "New" are too short to be understood alone
            const bool isMenuBar = (qobject_cast<const QMenuBar*>(&menu) != nullptr);
            collectMenuCommands(*action->menu(), isMenuBar ? QString() : text + ": ", commands);
            continue;
        }

        QPointer<QAction> safeAction(action);
        commands.push_back({ prefix + text, action->shortcut().toString(QKeySequence::NativeText), action->icon(),
                             [safeAction]() { if (safeAction) safeAction->trigger(); } });
    }
}

void MainWindow::on_actionCommandPalette_triggered()
{
    std::vector<CommandPalette::Command> commands;
    collectMenuCommands(*menuBar(), QString(), commands);

    const auto docks = findChildren<QDockWidget*>(Qt::FindDirectChildrenOnly);
    for (QDockWidget* dock : docks)
    {
        if (dockWidgetArea(dock) == Qt::NoDockWidgetArea) continue;
        QPointer<QDockWidget> safeDock(dock);
        commands.push_back({ "Show Panel: " + dock->windowTitle(), QString(), QIcon(),
                             [safeDock]() { if (safeDock) { safeDock->show(); safeDock->raise(); } } });
    }

    if (auto project = CEGUIManager::Instance().getCurrentProject())
    {
        const QStringList paths = projectManager->getFilePaths();
        for (const QString& path : paths)
            commands.push_back({ QFileInfo(path).fileName(), project->getRelativePathOf(path), QIcon(":/icons/actions/open_file.png"),
                                 [this, path]() { openEditorTab(path); } });
    }

    auto layoutEditor = dynamic_cast<LayoutEditor*>(currentEditor);
    if (layoutEditor && layoutEditor->getVisualMode()->isVisible())
    {
        auto visualMode = layoutEditor->getVisualMode();
        std::vector<LayoutManipulator*> widgets;
        if (auto root = visualMode->getScene()->getRootWidgetManipulator())
        {
            root->getChildLayoutManipulators(widgets, true);
            widgets.insert(widgets.begin(), root);
        }
        for (const LayoutManipulator* widget : widgets)
        {
            if (widget->shouldBeSkipped()) continue;
            const QString path = widget->getWidgetPath();
            commands.push_back({ path, widget->getWidgetType(), QIcon(":/icons/project_items/layout.png"), [visualMode, path]()
            {
                auto manipulator = visualMode->getScene()->getManipulatorByPath(path);
                if (!manipulator) return;
                visualMode->getScene()->clearSelection();
                visualMode->getScene()->selectWidgetsByPaths({ path });
                visualMode->getView()->ensureVisible(manipulator);
            } });
        }
    }

    CommandPalette palette(std::move(commands), this);
    if (auto command = palette.choose()) command->run();
}

// Asks before another project replaces the loaded one.
// Skips modified projects because confirmProjectClosing() asks to save or discard them.
bool MainWindow::confirmProjectReplacing()
{
    auto project = CEGUIManager::Instance().getCurrentProject();
    if (!project || project->isModified()) return true;

    return QMessageBox::question(this,
                                 "Another project already opened!",
                                 "Before opening a project, you should close the one currently opened. "
                                 "Do you want to close the project \"" + project->getName() + "\"?",
                                 QMessageBox::Yes | QMessageBox::Cancel,
                                 QMessageBox::Cancel) == QMessageBox::Yes;
}

bool MainWindow::confirmProjectClosing()
{
    if (auto project = CEGUIManager::Instance().getCurrentProject())
    {
        if (project->isModified())
        {
            auto result = QMessageBox::question(this,
                                                "Project file has changes!",
                                                "There are unsaved changes in the project file being closed. "
                                                "Do you want to save them?\n"
                                                "(Pressing Discard you will lose the changes!)",
                                                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                                QMessageBox::Save);

            if (result == QMessageBox::Save)
                project->save();
            else if (result != QMessageBox::Discard)
                return false;
        }
    }

    return true;
}

void MainWindow::loadProject(const QString& path)
{
    if (path.isEmpty()) return;

    if (!on_actionCloseProject_triggered()) return;

    CEGUIManager::Instance().loadProject(path);
    auto currProject = CEGUIManager::Instance().getCurrentProject();

    if (!currProject) return;

    updateProjectDependentUI(currProject);

    // Restore tabs
    const QString key = "projectState/" + currProject->uuid.toString(QUuid::StringFormat::WithBraces);
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
    if (settings->contains(key + "/tabs"))
    {
        // Close remaining tabs to restore saved tabs in desired order
        on_actionCloseAllTabs_triggered();

        QStringList openedTabs = settings->value(key + "/tabs").toStringList();
        for (auto&& filePath : openedTabs)
        {
            const auto absPath = currProject->getAbsolutePathOf(filePath);
            if (QFileInfo(absPath).exists())
                openEditorTab(absPath);
        }

        if (settings->contains(key + "/currentTab"))
        {
            activateEditorTabByFilePath(currProject->getAbsolutePathOf(settings->value(key + "/currentTab").toString()));
            if (currentEditor) currentEditor->restoreState(*settings, key);
        }
    }
}

void MainWindow::on_actionNewProject_triggered()
{
    if (!confirmProjectReplacing()) return;

    NewProjectDialog newProjectDialog;
    if (newProjectDialog.exec() != QDialog::Accepted) return;

    // The dialog was accepted, close any open project
    if (!on_actionCloseProject_triggered()) return;

    // Create a new project
    auto newProject = CEGUIManager::Instance().createProject(newProjectDialog.getFilePath(), newProjectDialog.isCreateResourceDirsSelected());

    // Open project settings dialog
    on_actionProjectSettings_triggered();

    // Save the project with the settings that were potentially set in the project settings dialog
    newProject->save();

    updateProjectDependentUI(CEGUIManager::Instance().getCurrentProject());
}

void MainWindow::on_actionOpenProject_triggered()
{
    if (!confirmProjectReplacing()) return;

    auto fileName = QFileDialog::getOpenFileName(this,
                                                "Open existing project file",
                                                "",
                                                QString("CEED project files (*.%1)").arg(CEGUIManager::ceedProjectExtension()));
    loadProject(fileName);
}

void MainWindow::on_actionProjectSettings_triggered()
{
    if (!CEGUIManager::Instance().isProjectLoaded()) return;

    // Since we are effectively unloading the project and potentially nuking resources of it
    // we should definitely unload all tabs that rely on it to prevent segfaults and other
    // nasty phenomena
    if (!closeAllTabsRequiringProject())
    {
        QMessageBox::information(this,
                                 "Project dependent tabs still open!",
                                 "You can't alter project's settings while having tabs that "
                                 "depend on the project and its resources opened!");
        return;
    }

    ProjectSettingsDialog dialog(*CEGUIManager::Instance().getCurrentProject(), this);
    if (dialog.exec() == QDialog::Accepted)
    {
        dialog.apply(*CEGUIManager::Instance().getCurrentProject());
        CEGUIManager::Instance().syncProjectToCEGUIInstance();
        projectManager->rescan();
    }
}

void MainWindow::on_actionFullScreen_triggered()
{
    if (isFullScreen())
    {
        if (wasMaximizedBeforeFullscreen)
            showMaximized();
        else
            showNormal();
    }
    else
    {
        wasMaximizedBeforeFullscreen = isMaximized();
        showFullScreen();
    }
}

void MainWindow::on_actionStatusbar_toggled(bool isChecked)
{
    statusBar()->setVisible(isChecked);
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
    settings->setValue("window-statusbar", isChecked);
}

void MainWindow::on_actionQuickstartGuide_triggered()
{
    QDir docDir(qobject_cast<Application*>(qApp)->getDocumentationPath());
    QDesktopServices::openUrl(QUrl::fromLocalFile(docDir.absoluteFilePath("quickstart-guide.pdf")));
}

void MainWindow::on_actionUserManual_triggered()
{
    QDir docDir(qobject_cast<Application*>(qApp)->getDocumentationPath());
    QDesktopServices::openUrl(QUrl::fromLocalFile(docDir.absoluteFilePath("user-manual.pdf")));
}

void MainWindow::on_actionWikiPage_triggered()
{
    QDesktopServices::openUrl(QUrl("http://www.cegui.org.uk/wiki/index.php/CEED", QUrl::TolerantMode));
}

void MainWindow::on_actionDiscord_triggered()
{
    QDesktopServices::openUrl(QUrl("https://discord.gg/pjEmpXmhXe", QUrl::TolerantMode));
}

void MainWindow::on_actionForum_triggered()
{
    QDesktopServices::openUrl(QUrl("http://www.cegui.org.uk/phpBB2/viewforum.php?f=15", QUrl::TolerantMode));
}

void MainWindow::on_actionReportBug_triggered()
{
    QDesktopServices::openUrl(QUrl("https://github.com/cegui/ceed-cpp/issues/new", QUrl::TolerantMode));
}

void MainWindow::on_actionCEGUIDebugInfo_triggered()
{
    CEGUIManager::Instance().showDebugInfo();
}

void MainWindow::on_actionAbout_triggered()
{
    AboutDialog dlg;
    dlg.exec();
}

void MainWindow::on_actionLicense_triggered()
{
    LicenseDialog dlg;
    dlg.exec();
}

void MainWindow::on_actionQt_triggered()
{
    QApplication::aboutQt();
}

void MainWindow::on_actionPreferences_triggered()
{
    settingsDialog->show();
}

void MainWindow::slot_tabBarCustomContextMenuRequested(const QPoint& pos)
{
    auto tabIdx = ui->tabs->tabBar()->tabAt(pos);
    ui->tabs->setCurrentIndex(tabIdx);

    QMenu menu(this);
    menu.addAction(ui->actionCloseTab);
    menu.addSeparator();
    menu.addAction(ui->actionCloseOtherTabs);
    menu.addAction(ui->actionCloseAllTabs);
    menu.addSeparator();

    auto editor = getEditorForTab(ui->tabs->widget(tabIdx));
    QAction* actionCopyName = menu.addAction("Copy Name");
    actionCopyName->setEnabled(editor != nullptr);
    connect(actionCopyName, &QAction::triggered, this, [editor]()
    {
        if (editor)
            QApplication::clipboard()->setText(QFileInfo(editor->getFilePath()).fileName());
    });

    auto* project = CEGUIManager::Instance().getCurrentProject();
    QAction* actionCopyRelativePath = menu.addAction("Copy Relative Path");
    actionCopyRelativePath->setEnabled(editor != nullptr && project != nullptr);
    connect(actionCopyRelativePath, &QAction::triggered, this, [editor, project]()
    {
        if (editor && project)
            QApplication::clipboard()->setText(QDir::cleanPath(project->getRelativePathOf(editor->getFilePath())));
    });

    menu.addAction(ui->actionTabCopyFullPath);
    menu.addAction(ui->actionOpenContainingFolder);

    menu.exec(ui->tabs->tabBar()->mapToGlobal(pos));
}

void MainWindow::on_tabs_currentChanged(int index)
{
    auto newEditor = getEditorForTab(index);
    if (currentEditor == newEditor) return;

    // To fight flicker
    ui->tabs->setUpdatesEnabled(false);

    // Restores hidden panels before switching so editors save and restore their visible state
    setPanelsHidden(false);

    if (currentEditor)
    {
        disconnect(currentEditor, &EditorBase::undoAvailable, this, &MainWindow::onUndoAvailable);
        disconnect(currentEditor, &EditorBase::redoAvailable, this, &MainWindow::onRedoAvailable);
        disconnect(currentEditor, &EditorBase::filePathChanged, this, &MainWindow::onEditorFilePathChanged);
        disconnect(currentEditor, &EditorBase::fileChangedExternally, this, &MainWindow::onEditorFileChangedExternally);

        currentEditor->deactivate(*this);

        ui->menuEditor->clear();
        ui->menuEditor->menuAction()->setVisible(false);
        ui->menuEditor->menuAction()->setEnabled(false);

        // Also reset texts in case the tabbed editor messed with them
        ui->actionUndo->setEnabled(false);
        ui->actionRedo->setEnabled(false);
        ui->actionUndo->setText("Undo");
        ui->actionRedo->setText("Redo");

        undoViewer->setUndoStack(nullptr);
    }

    setStatusMessage("");

    currentEditor = newEditor;

    const bool hasEditor = (currentEditor != nullptr);
    fsBrowser->activeFileDirectoryButton()->setEnabled(hasEditor);
    ui->actionRevert->setEnabled(hasEditor);
    ui->actionSave->setEnabled(hasEditor && currentEditor->hasChanges());
    ui->actionSaveAs->setEnabled(hasEditor);
    ui->actionCloseTab->setEnabled(hasEditor);
    ui->actionCloseOtherTabs->setEnabled(hasEditor);
    ui->actionTabCopyFullPath->setEnabled(hasEditor);
    ui->actionOpenContainingFolder->setEnabled(hasEditor);

    if (currentEditor)
    {
        // If the file was changed by an external program, ask the user to reload the changes
        if (currentEditor->isModifiedExternally())
            onEditorFileChangedExternally();

        currentEditor->activate(*this);

        auto undoStack = currentEditor->getUndoStack();
        if (undoStack)
        {
            undoViewer->setUndoStack(undoStack);

            ui->actionUndo->setEnabled(undoStack->canUndo());
            ui->actionRedo->setEnabled(undoStack->canRedo());
            ui->actionUndo->setText("Undo " + undoStack->undoText());
            ui->actionRedo->setText("Redo " + undoStack->redoText());
        }

        connect(currentEditor, &EditorBase::undoAvailable, this, &MainWindow::onUndoAvailable);
        connect(currentEditor, &EditorBase::redoAvailable, this, &MainWindow::onRedoAvailable);
        connect(currentEditor, &EditorBase::filePathChanged, this, &MainWindow::onEditorFilePathChanged);
        connect(currentEditor, &EditorBase::fileChangedExternally, this, &MainWindow::onEditorFileChangedExternally);
    }

    setPanelsHidden(ui->actionHidePanels->isChecked());

    ui->tabs->setUpdatesEnabled(true);
}

bool MainWindow::on_tabs_tabCloseRequested(int index)
{
    EditorBase* editor = getEditorForTab(index);

    // If it is not an editor tab, close it
    if (!editor) return true;

    if (!editor->confirmClosing()) return false;

    closeEditorTab(editor);
    return true;
}

void MainWindow::on_actionCloseTab_triggered()
{
    on_tabs_tabCloseRequested(ui->tabs->currentIndex());
}

void MainWindow::on_actionCloseOtherTabs_triggered()
{
    auto currTab = ui->tabs->currentWidget();
    int i = 0;
    while (i < ui->tabs->count())
    {
        // Don't close current & cancelled by user due to unsaved changes
        if (ui->tabs->widget(i) == currTab)
            ++i;
        else if (!on_tabs_tabCloseRequested(i))
            ++i;
    }
}

void MainWindow::on_actionCloseAllTabs_triggered()
{
    int i = 0;
    while (i < ui->tabs->count())
    {
        // Don't close ones cancelled by user due to unsaved changes
        if (!on_tabs_tabCloseRequested(i))
            ++i;
    }
}

void MainWindow::on_actionTabCopyFullPath_triggered()
{
    if (auto editor = getEditorForTab(ui->tabs->currentWidget()))
    {
        auto path = editor->getFilePath();
        auto&& settings = qobject_cast<Application*>(qApp)->getSettings();
        if (settings->getEntryValue("global/app/copy_path_os_separators").toBool())
            path = QDir::toNativeSeparators(path);
        QApplication::clipboard()->setText(path);
    }
}

void MainWindow::on_actionOpenContainingFolder_triggered()
{
    if (auto editor = getEditorForTab(ui->tabs->currentWidget()))
        Utils::showInGraphicalShell(editor->getFilePath());
}

void MainWindow::on_actionPreviousTab_triggered()
{
    if (ui->tabs->count() < 2) return;
    int index = ui->tabs->currentIndex() - 1;
    if (index < 0)
        index += ui->tabs->count();
    ui->tabs->setCurrentIndex(index);
}

void MainWindow::on_actionNextTab_triggered()
{
    if (ui->tabs->count() < 2) return;
    int index = ui->tabs->currentIndex() + 1;
    if (index >= ui->tabs->count())
        index = 0;
    ui->tabs->setCurrentIndex(index);
}

// Opens editor tab. Creates new editor if such file wasn't opened yet and if it was opened,
// it just makes the tab current.
void MainWindow::openEditorTab(const QString& absolutePath)
{
    if (activateEditorTabByFilePath(absolutePath)) return;

    initEditor(createEditorForFile(absolutePath));
}

// Closes given editor tab.
void MainWindow::closeEditorTab(EditorBase* editor)
{
    auto it = std::find_if(activeEditors.begin(), activeEditors.end(), [editor](const EditorBasePtr& element)
    {
        return element.get() == editor;
    });
    if (it == activeEditors.end()) return;

    const int tabIndex = ui->tabs->indexOf(editor->getWidget());

    editor->finalize();
    editor->destroy();

    if (tabIndex >= 0) ui->tabs->removeTab(tabIndex);

    activeEditors.erase(it);
    updateStartPage();
}

// Attempts to close all tabs that require a project opened.
// This is usually done when project settings are altered and CEGUI instance has to be reloaded
// or when project is being closed and we can no longer rely on resource availability.
bool MainWindow::closeAllTabsRequiringProject()
{
    int i = 0;
    while (i < ui->tabs->count())
    {
        auto editor = getEditorForTab(i);
        if (editor->requiresProject())
        {
            // If the method returns False user pressed Cancel so in that case
            // we cancel the entire operation
            if (!on_tabs_tabCloseRequested(i)) return false;

            continue;
        }

        ++i;
    }

    return true;
}

EditorBase* MainWindow::getEditorForTab(int index) const
{
    return (index < 0) ? nullptr : getEditorForTab(ui->tabs->widget(index));
}

EditorBase* MainWindow::getEditorForTab(QWidget* tabWidget) const
{
    if (!tabWidget) return nullptr;

    auto it = std::find_if(activeEditors.begin(), activeEditors.end(), [tabWidget](const EditorBasePtr& element)
    {
        return element->getWidget() == tabWidget;
    });
    return (it == activeEditors.end()) ? nullptr : it->get();
}

// Activates (makes current) the tab for the path specified
bool MainWindow::activateEditorTabByFilePath(const QString& absolutePath)
{
    QString path = QDir::cleanPath(absolutePath);
    for (auto&& editor : activeEditors)
    {
        if (editor->getFilePath() == absolutePath)
        {
            ui->tabs->setCurrentWidget(editor->getWidget());
            return true;
        }
    }
    return false;
}

// Creates a new editor for file at given absolutePath. This always creates a new editor,
// it is not advised to use this method directly, use openEditorTab instead.
EditorBasePtr MainWindow::createEditorForFile(const QString& absolutePath)
{
    EditorBasePtr ret = nullptr;

    QString projectRelativePath;
    if (CEGUIManager::Instance().isProjectLoaded())
        projectRelativePath = QDir(CEGUIManager::Instance().getCurrentProject()->getAbsolutePathOf("")).relativeFilePath(absolutePath);
    else
        projectRelativePath = "<No project opened>";

    if (!QFileInfo(absolutePath).exists())
    {
        ret.reset(new NoEditor(absolutePath,
               tr("Couldn't find '%1' (project relative path: '%2'), please check that that your project's "
               "base directory is set up correctly and that you hadn't deleted "
               "the file from your HDD. Consider removing the file from the project.").arg(absolutePath).arg(projectRelativePath)));
    }
    else
    {
        std::vector<EditorFactoryBase*> possibleFactories;
        for (auto& factory : editorFactories)
        {
            if (factory->canEditFile(absolutePath))
                possibleFactories.push_back(factory.get());
        }

        // At this point if possibleFactories is [], no registered tabbed editor factory wanted
        // to accept the file, so we create MessageTabbedEditor that will simply
        // tell the user that given file can't be edited
        // IMO this is a reasonable compromise and plays well with the rest of
        // the editor without introducing exceptions, etc...
        if (possibleFactories.empty())
        {
            ret.reset(new NoEditor(absolutePath,
                tr("No included tabbed editor was able to accept '%1' "
                "(project relative path: '%2'), please check that it's a file CEED "
                "supports and that it has the correct extension "
                "(CEED enforces proper extensions)").arg(absolutePath).arg(projectRelativePath)));
        }
        else
        {
            // One or more factories wants to accept the file
            EditorFactoryBase* factory = nullptr;
            if (possibleFactories.size() == 1)
            {
                // It's decided, just one factory wants to accept the file
                factory = possibleFactories[0];
            }
            else
            {
                // More than 1 factory wants to accept the file, offer a dialog and let user choose
                MultiplePossibleFactoriesDialog dialog(possibleFactories, this);
                if (dialog.exec() == QDialog::Accepted)
                    factory = dialog.getSelectedFactory();
            }

            if (factory)
            {
                if (!CEGUIManager::Instance().isProjectLoaded() && factory->requiresProject())
                {
                    ret.reset(new NoEditor(absolutePath,
                        "Opening this file requires you to have a project opened!"));
                }
                else
                {
                    ret = factory->create(absolutePath);
                }
            }
            else
            {
                ret.reset(new NoEditor(absolutePath,
                                       tr("You failed to choose an editor to open '%1' with (project relative path: '%2')."
                                          ).arg(absolutePath, projectRelativePath)));
            }
        }
    }

    return ret;
}

void MainWindow::on_actionOpenFile_triggered()
{
    QString defaultDir;
    if (currentEditor && !currentEditor->getFilePath().isEmpty())
        defaultDir = QFileInfo(currentEditor->getFilePath()).dir().path();
    else if (CEGUIManager::Instance().isProjectLoaded())
        defaultDir = CEGUIManager::Instance().getCurrentProject()->getAbsolutePathOf("");

    QString fileName = QFileDialog::getOpenFileName(this,
                                                    "Open File",
                                                    defaultDir,
                                                    editorFactoryFileFilters.join(";;"),
                                                    &editorFactoryFileFilters[0]);
    if (!fileName.isEmpty())
        openEditorTab(fileName);
}

void MainWindow::openRecentProject(const QString& path)
{
    if (QFileInfo(path).exists())
    {
        if (confirmProjectReplacing())
            loadProject(path);
    }
    else
    {
        QMessageBox msgBox(this);
        msgBox.setText("Project \"" + path + "\" was not found.");
        msgBox.setInformativeText("The project file does not exist; it may have been moved or deleted."
                                  " Do you want to remove it from the recently used list?");
        msgBox.addButton(QMessageBox::Cancel);
        auto removeButton = msgBox.addButton("&Remove", QMessageBox::YesRole);
        msgBox.setDefaultButton(removeButton);
        msgBox.setIcon(QMessageBox::Question);
        msgBox.exec();

        if (msgBox.clickedButton() == removeButton)
            recentlyUsedProjects->removeRecentlyUsed(path);
    }
}

void MainWindow::openRecentFile(const QString& path)
{
    if (QFileInfo(path).exists())
    {
        openEditorTab(path);
    }
    else
    {
        QMessageBox msgBox(this);
        msgBox.setText("File \"" + path + "\" was not found.");
        msgBox.setInformativeText("The file does not exist; it may have been moved or deleted."
                                  " Do you want to remove it from the recently used list?");
        msgBox.addButton(QMessageBox::Cancel);
        auto removeButton = msgBox.addButton("&Remove", QMessageBox::YesRole);
        msgBox.setDefaultButton(removeButton);
        msgBox.exec();

        if (msgBox.clickedButton() == removeButton)
            recentlyUsedFiles->removeRecentlyUsed(path);
    }
}

void MainWindow::onUndoAvailable(bool available, const QString& text)
{
    ui->actionUndo->setEnabled(available);
    ui->actionUndo->setText(text.isEmpty() ? "Undo" : "Undo " + text);
}

void MainWindow::onRedoAvailable(bool available, const QString& text)
{
    ui->actionRedo->setEnabled(available);
    ui->actionRedo->setText(text.isEmpty() ? "Redo" : "Redo " + text);
}

void MainWindow::onEditorFilePathChanged(const QString& /*oldPath*/, const QString& newPath)
{
    EditorBase* editor = qobject_cast<EditorBase*>(sender());
    assert(editor);
    if (!editor) return;

    // File is created or name is changed. Since saveAs doesn't delete
    // a previous file, it is not removed from recent files here.
    recentlyUsedFiles->addRecentlyUsed(newPath);

    const int tabIndex = ui->tabs->indexOf(editor->getWidget());
    ui->tabs->setTabText(tabIndex, editor->getLabelText());
    ui->tabs->setTabToolTip(tabIndex, editor->getFilePath());
}

void MainWindow::onEditorContentsChanged(bool isModified)
{
    EditorBase* editor = qobject_cast<EditorBase*>(sender());
    assert(editor);
    if (!editor) return;

    if (editor == currentEditor)
        ui->actionSave->setEnabled(isModified);

    const int tabIndex = ui->tabs->indexOf(editor->getWidget());
    if (isModified)
        ui->tabs->setTabIcon(tabIndex, QIcon(":/icons/tabs/has_changes.png"));
    else
        ui->tabs->setTabIcon(tabIndex, QIcon());
}

// Pops a alert menu open asking the user s/he would like to reload the
// file due to external changes being made
void MainWindow::onEditorFileChangedExternally()
{
    // If multiple file writes are made by an external program,
    // multiple pop-ups will appear. Prevent that with a switch.
    if (displayingReloadAlert) return;

    displayingReloadAlert = true;

    // Slot is called directly on editor activation, sender will be null,
    // and we should use currentEditor in that case.
    EditorBase* editor = qobject_cast<EditorBase*>(sender());
    if (!editor) editor = currentEditor;
    if (!editor) return;

    if (QFileInfo::exists(editor->getFilePath()))
    {
        // File changed
        auto ret = QMessageBox::question(this,
                                         "File has been modified externally!",
                                         "The file that you have currently opened has been modified outside the CEGUI Unified Editor."
                                         "\n\nReload the file?\n\nIf you select Yes, ALL UNDO HISTORY WILL BE DESTROYED!",
                                         QMessageBox::No | QMessageBox::Yes,
                                         QMessageBox::No); // defaulting to No is safer IMO

        editor->resolveSyncConflict(ret == QMessageBox::Yes);
    }
    else
    {
        // File moved or deleted
        auto ret = QMessageBox::question(this,
                                         "File has been moved or deleted externally!",
                                         "The file that you have currently opened has been moved or deleted form the disk."
                                         "\n\nKeep the file opened?",
                                         QMessageBox::No | QMessageBox::Yes,
                                         QMessageBox::Yes);

        if (ret == QMessageBox::Yes)
            editor->resolveSyncConflict(false);
        else
            closeEditorTab(editor);
    }

    displayingReloadAlert = false;
}

void MainWindow::on_actionZoomIn_triggered()
{
    if (currentEditor) currentEditor->zoomIn();
}

void MainWindow::on_actionZoomOut_triggered()
{
    if (currentEditor) currentEditor->zoomOut();
}

void MainWindow::on_actionZoomReset_triggered()
{
    if (currentEditor) currentEditor->zoomReset();
}

void MainWindow::on_actionUndo_triggered()
{
    if (currentEditor) currentEditor->undo();
}

void MainWindow::on_actionRedo_triggered()
{
    if (currentEditor) currentEditor->redo();
}

void MainWindow::on_actionRevert_triggered()
{
    if (!currentEditor) return;

    auto ret = QMessageBox::question(this,
                                    "Are you sure you want to revert to file on hard disk?",
                                    "Reverting means that the file will be reloaded to the "
                                    "state it is in on the HDD.\n\nRevert?\n\n"
                                    "If you select Yes, ALL UNDO HISTORY MIGHT BE DESTROYED!\n"
                                    "(though I will preserve it if possible)",
                                    QMessageBox::No | QMessageBox::Yes,
                                    QMessageBox::No); // defaulting to No is safer IMO

    if (ret == QMessageBox::Yes) currentEditor->revert();
}

void MainWindow::on_actionCut_triggered()
{
    if (currentEditor) currentEditor->cut();
}

void MainWindow::on_actionCopy_triggered()
{
    if (currentEditor) currentEditor->copy();
}

void MainWindow::on_actionPaste_triggered()
{
    if (currentEditor) currentEditor->paste();
}

void MainWindow::on_actionDuplicate_triggered()
{
    if (currentEditor) currentEditor->duplicate();
}

void MainWindow::on_actionDelete_triggered()
{
    if (currentEditor) currentEditor->deleteSelected();
}

void MainWindow::on_actionSave_triggered()
{
    if (currentEditor) currentEditor->save();
}

void MainWindow::on_actionSaveAs_triggered()
{
    if (!currentEditor) return;

    if (currentEditor->getFilePath().isEmpty())
    {
        // The new file saving dialog is handled inside an EditorBase
        // FIXME: REFACTOR!
        currentEditor->saveAs("");
    }
    else
    {
        QStringList ext = currentEditor->getFileExtensions();

        QStringList filters;
        filters.append(QString("%1 files (%2)").arg(currentEditor->getFileTypesDescription(), "*." + ext.join(" *.")));
        filters.append("All files (*)");

        QFileDialog dialog(this, "Save as", QFileInfo(currentEditor->getFilePath()).dir().path(), filters.join(";;"));
        dialog.setDefaultSuffix(ext[0]);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.selectFile(currentEditor->getFilePath());

        if (dialog.exec())
            currentEditor->saveAs(dialog.selectedFiles()[0]);
    }
}

// Saves all opened tabbed editors and opened project (if any)
void MainWindow::on_actionSaveAll_triggered()
{
    auto project =  CEGUIManager::Instance().getCurrentProject();
    if (project) project->save();

    for (auto&& editor : activeEditors)
        editor->save();
}

void MainWindow::on_actionSaveProject_triggered()
{
    auto project =  CEGUIManager::Instance().getCurrentProject();
    if (project) project->save();
}

bool MainWindow::on_actionCloseProject_triggered()
{
    auto currProject = CEGUIManager::Instance().getCurrentProject();
    if (!currProject) return true;

    if (!confirmProjectClosing()) return false;

    // Remember opened tabs before exit, to restore on project reload
    if (!currProject->uuid.isNull())
    {
        auto&& settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
        const QString key = "projectState/" + currProject->uuid.toString(QUuid::StringFormat::WithBraces);
        settings->remove(key);

        // Store in UI tab order
        QStringList openedTabs;
        for (int i = 0; i < ui->tabs->count(); ++i)
        {
            if (auto editor = getEditorForTab(i))
            {
                const auto filePath = currProject->getRelativePathOf(QDir::fromNativeSeparators(QDir::cleanPath(editor->getFilePath())));
                if (!filePath.isEmpty())
                {
                    openedTabs.append(filePath);
                    if (editor == currentEditor)
                    {
                        settings->setValue(key + "/currentTab", filePath);
                        currentEditor->saveState(*settings, key);
                    }
                }
            }
        }

        if (!openedTabs.isEmpty())
            settings->setValue(key + "/tabs", openedTabs);
    }

    // Keep the project open if the user cancels closing a file with unsaved changes
    if (!closeAllTabsRequiringProject()) return false;

    updateProjectDependentUI(nullptr);
    CEGUIManager::Instance().unloadProject();

    return true;
}

void MainWindow::on_actionReloadResources_triggered()
{
    // Since we are effectively unloading the project and potentially nuking resources of it
    // we should definitely unload all tabs that rely on it to prevent segfaults and other
    // nasty phenomena

    // We will remember previously opened tabs requiring a project so that we can load them up after we are done
    QStringList filePathsToLoad;
    int i = 0;
    while (i < ui->tabs->count())
    {
        auto editor = getEditorForTab(i);
        if (editor->requiresProject())
            filePathsToLoad.append(editor->getFilePath());

        ++i;
    }

    QString currEditorFilePath = currentEditor ? currentEditor->getFilePath() : "";

    if (!closeAllTabsRequiringProject())
    {
        QMessageBox::information(this,
                                 "Project dependent tabs still open!",
                                 "You can't reload project's resources while having tabs that "
                                 "depend on the project and its resources opened!");
        return;
    }

    CEGUIManager::Instance().syncProjectToCEGUIInstance();

    // Load previously loaded tabs requiring a project opened
    for (auto& filePath : filePathsToLoad)
        openEditorTab(filePath);

    // Previously active editor to be loaded last, this makes it active again
    if (!currEditorFilePath.isEmpty())
        openEditorTab(currEditorFilePath);
}

void MainWindow::on_actionNewLayout_triggered()
{
    for (auto& factory : editorFactories)
    {
        if (auto typedFactory = dynamic_cast<LayoutEditorFactory*>(factory.get()))
        {
            openNewEditor(typedFactory);
            return;
        }
    }
}

void MainWindow::on_actionNewImageset_triggered()
{
    for (auto& factory : editorFactories)
    {
        if (auto typedFactory = dynamic_cast<ImagesetEditorFactory*>(factory.get()))
        {
            openNewEditor(typedFactory);
            return;
        }
    }
}

void MainWindow::on_actionNewOtherFile_triggered()
{
    for (auto& factory : editorFactories)
    {
        if (auto typedFactory = dynamic_cast<TextEditorFactory*>(factory.get()))
        {
            openNewEditor(typedFactory);
            return;
        }
    }
}

void MainWindow::on_actionCheckForUpdates_triggered()
{
    // Forced check for update removes a failed flag which prevents an auto-update
    auto app = qobject_cast<Application*>(qApp);
    app->getSettings()->getQSettings()->remove("update/failed");
    app->checkForUpdates(true);
}

void MainWindow::openNewEditor(EditorFactoryBase* factory)
{
    if (!factory) return;

    if (factory->requiresProject() && !CEGUIManager::Instance().isProjectLoaded())
    {
        QMessageBox::warning(this, _title, tr("Creating this file requires you to have a project opened!"));
        return;
    }

    initEditor(factory->create(QString()));
}

void MainWindow::initEditor(EditorBasePtr editor)
{
    if (!editor) return;

    const auto& filePath = editor->getFilePath();

    // Will cleanup itself inside if something went wrong
    editor->initialize();

    // NB: intentionally before ui->tabs->... to make getEditorForTab() in on_tabs_currentChanged() work
    auto editorPtr = editor.get();
    activeEditors.push_back(std::move(editor));

    // Show the tab widget before adding the tab because a hidden editor cannot take focus
    _startPage->hide();
    ui->tabs->show();

    const int newTabIdx = ui->tabs->addTab(editorPtr->getWidget(), editorPtr->getLabelText());
    ui->tabs->setTabToolTip(newTabIdx, filePath);
    ui->tabs->setCurrentWidget(editorPtr->getWidget());

    if (!filePath.isEmpty()) recentlyUsedFiles->addRecentlyUsed(filePath);

    connect(editorPtr, &EditorBase::contentsChanged, this, &MainWindow::onEditorContentsChanged);
}

bool MainWindow::focusOnProperty(const QString& name, bool startEdit) const
{
    auto props = getPropertyWidget()->propertySet()->findChildProperties(name);
    return !props.empty() && focusOnProperty(*props.begin(), startEdit);
}

bool MainWindow::focusOnProperty(QtnPropertyBase* prop, bool startEdit) const
{
    if (!prop) return false;

    _propertyPanel->clearFilter();

    auto propertyWidget = getPropertyWidget();
    propertyWidget->propertyView()->setActiveProperty(prop, true);
    propertyWidget->propertyView()->setFocus();

    if (startEdit)
    {
        QTimer::singleShot(0, [propertyWidget]()
        {
            // TODO: check if application is exiting!

            // Async to let the property delegate redraw sub-items. Otherwise will not work.
            QKeyEvent startEdit(QKeyEvent::Type::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(propertyWidget->propertyView(), &startEdit);
        });
    }

    return true;
}
