#include "src/editors/layout/LayoutVisualMode.h"
#include "src/editors/layout/LayoutEditor.h"
#include "src/editors/layout/LayoutUndoCommands.h"
#include "src/cegui/CEGUIManager.h"
#include "src/cegui/CEGUIUtils.h"
#include "src/ui/CEGUIWidget.h"
#include "src/ui/CEGUIGraphicsView.h"
#include "src/ui/layout/LayoutCodePreview.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/ui/layout/PropertyPanel.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/layout/CreateWidgetDockWidget.h"
#include "src/ui/layout/WidgetHierarchyDockWidget.h"
#include "src/ui/layout/WidgetHierarchyTreeView.h"
#include "src/util/Settings.h"
#include "src/util/SettingsEntry.h"
#include "src/util/Utils.h"
#include <qstandardpaths.h>
#include "src/Application.h"
#include <CEGUI/WindowManager.h>
#include <CEGUI/widgets/TabControl.h>
#include <CEGUI/widgets/ScrollablePane.h>
#include <qboxlayout.h>
#include <qsplitter.h>
#include <qtoolbar.h>
#include <qmimedata.h>
#include <qdatetime.h>
#include <qdir.h>
#include <qdesktopservices.h>
#include <qurl.h>
#include <qclipboard.h>
#include <qbuffer.h>
#include <qinputdialog.h>
#include <unordered_set>

LayoutVisualMode::LayoutVisualMode(LayoutEditor& editor)
    : IEditMode(editor)
{
    scene = new LayoutScene(*this);
    hierarchyDockWidget = new WidgetHierarchyDockWidget(*this);
    createWidgetDockWidget = new CreateWidgetDockWidget(this);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setLayout(layout);

    Application* app = qobject_cast<Application*>(qApp);

    auto&& settings = app->getSettings();
    const bool continuousRendering = settings->getEntryValue("layout/visual/continuous_rendering").toBool();

    scene->ensureDefaultFontExists();

    ceguiWidget = new CEGUIWidget(this);
    codePreview = new LayoutCodePreview(*this);

    auto splitter = new QSplitter(this);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(ceguiWidget);
    splitter->addWidget(codePreview);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    layout->addWidget(createToolbar());
    layout->addWidget(splitter, 1);
    ceguiWidget->setScene(scene);
    ceguiWidget->setViewFeatures(true, true, continuousRendering, true);

    actionAbsoluteMode = app->getAction("layout/absolute_mode");
    actionAbsoluteIntegerMode = app->getAction("layout/abs_integers_mode");
    actionSnapGrid = app->getAction("layout/snap_grid");
    actionScreenshot = app->getAction("layout/screenshot");
    actionOpenScreenshotFolder = app->getAction("layout/open_screenshot_folder");
    actionSelectParent = app->getAction("layout/select_parent");
    actionAlignHLeft = app->getAction("layout/align_hleft");
    actionAlignHCenter = app->getAction("layout/align_hcentre");
    actionAlignHRight = app->getAction("layout/align_hright");
    actionAlignVTop = app->getAction("layout/align_vtop");
    actionAlignVCenter = app->getAction("layout/align_vcentre");
    actionAlignVBottom = app->getAction("layout/align_vbottom");
    actionNormalizePosition = app->getAction("layout/normalise_position");
    actionNormalizeSize = app->getAction("layout/normalise_size");
    actionRoundPosition = app->getAction("layout/round_position");
    actionRoundSize = app->getAction("layout/round_size");
    actionMoveBackward = app->getAction("layout/move_backward_in_parent_list");
    actionMoveForward = app->getAction("layout/move_forward_in_parent_list");

    actionFocusFilterBox = app->getAction("layout/focus_property_inspector_filter_box");
    actionShowCode = app->getAction("layout/show_code");
    actionZoomFit = app->getAction("layout/zoom_fit");
    actionZoomSelection = app->getAction("layout/zoom_selection");

    codePreview->setVisible(actionShowCode->isChecked());
    connect(actionShowCode, &QAction::toggled, codePreview, &QWidget::setVisible);
    splitter->setSizes({ 600, 400 });
    connect(scene, &QGraphicsScene::changed, this, &LayoutVisualMode::updateSelectionInfo);

    scene->setupContextMenu();
    hierarchyDockWidget->setupContextMenu();

    initViewHelpText();

    auto onSnapGridSettingsChanged = [this]() { snapGridBrushValid = false; };
    connect(settings->getEntry("layout/visual/snap_grid_x"), &SettingsEntry::valueChanged, this, onSnapGridSettingsChanged);
    connect(settings->getEntry("layout/visual/snap_grid_y"), &SettingsEntry::valueChanged, this, onSnapGridSettingsChanged);
    connect(settings->getEntry("layout/visual/snap_grid_point_colour"), &SettingsEntry::valueChanged, this, onSnapGridSettingsChanged);
    connect(settings->getEntry("layout/visual/snap_grid_point_shadow_colour"), &SettingsEntry::valueChanged, this, onSnapGridSettingsChanged);
    connect(settings->getEntry("global/navigation/ctrl_zoom"), &SettingsEntry::valueChanged, this, [this]()
    {
        initViewHelpText();
    });
    connect(settings->getEntry("layout/visual/continuous_rendering"), &SettingsEntry::valueChanged, this, [this](const QVariant& value)
    {
        ceguiWidget->setViewFeatures(true, true, value.toBool(), true);
    });
    auto onAutoWidgetSettingsChanged = [this]()
    {
        scene->updateFromWidgets();
        scene->update();
    };
    connect(settings->getEntry("layout/visual/auto_widgets_selectable"), &SettingsEntry::valueChanged, this, onAutoWidgetSettingsChanged);
    connect(settings->getEntry("layout/visual/auto_widgets_show_outline"), &SettingsEntry::valueChanged, this, onAutoWidgetSettingsChanged);
    connect(settings->getEntry("layout/visual/hide_deadend_autowidgets"), &SettingsEntry::valueChanged, this, [this]()
    {
        hierarchyDockWidget->refresh();
    });
}

QToolBar* LayoutVisualMode::createToolbar()
{
    auto app = qobject_cast<Application*>(qApp);
    auto toolBar = new QToolBar(this);
    app->getMainWindow()->setupToolbar(toolBar);

    // An empty id adds a separator
    for (const char* id : { "align_hleft", "align_hcentre", "align_hright", "", "align_vtop", "align_vcentre", "align_vbottom", "",
                            "snap_grid", "absolute_mode", "abs_integers_mode", "", "normalise_position", "normalise_size",
                            "round_position", "round_size", "", "move_backward_in_parent_list", "move_forward_in_parent_list", "",
                            "show_anchors", "show_lc_handles", "", "show_code" })
    {
        if (*id)
            toolBar->addAction(app->getAction(QString("layout/") + id));
        else
            toolBar->addSeparator();
    }
    return toolBar;
}

void LayoutVisualMode::updateSelectionInfo()
{
    std::set<LayoutManipulator*> selectedWidgets;
    scene->collectSelectedWidgets(selectedWidgets);

    QString text;
    if (selectedWidgets.size() == 1)
    {
        const LayoutManipulator* manipulator = *selectedWidgets.begin();
        auto formatPx = [](qreal v) { return (std::abs(v) < 1e15) ? QString::number(qRound64(v)) : QString::number(v, 'g', 6); };
        text = QString("%1:  x %2, y %3, %4 x %5 px").arg(manipulator->getWidgetName(),
                formatPx(manipulator->pos().x()), formatPx(manipulator->pos().y()),
                formatPx(manipulator->rect().width()), formatPx(manipulator->rect().height()));
    }
    else if (selectedWidgets.size() > 1)
        text = QString("%1 widgets selected").arg(selectedWidgets.size());
    ceguiWidget->setSelectionText(text);
}

void LayoutVisualMode::zoomToSelection()
{
    std::set<LayoutManipulator*> selectedWidgets;
    scene->collectSelectedWidgets(selectedWidgets);

    QRectF rect;
    for (const LayoutManipulator* manipulator : selectedWidgets)
        rect |= manipulator->mapRectToScene(manipulator->rect());
    ceguiWidget->getView()->zoomToRect(rect, 4.0);
}

void LayoutVisualMode::initViewHelpText()
{
    Application* app = qobject_cast<Application*>(qApp);
    const bool ctrlZoom = app->getSettings()->getEntryValue("global/navigation/ctrl_zoom", true).toBool();
    ceguiWidget->getView()->setHelpText(
                QString("Shift+LMB drag - rubber band\n") +
                (ctrlZoom ?
                     "Wheel - vertical scrolling\nAlt+Wheel - horizontal scrolling\nCtrl+Wheel - zoom" :
                     "Wheel - zoom") +
                "\nF1 - hide this");
}

LayoutVisualMode::~LayoutVisualMode()
{
    if (auto oldRoot = getRootWidget())
    {
        CEGUIManager::ScopedOpenGLContext glGuard;
        CEGUI::WindowManager::getSingleton().destroyWindow(oldRoot);
    }

    delete hierarchyDockWidget;
    delete createWidgetDockWidget;
}

void LayoutVisualMode::activate(MainWindow& mainWindow, bool editorActivated)
{
    IEditMode::activate(mainWindow, editorActivated);

    hierarchyDockWidget->setEnabled(true);

    scene->updatePropertySet();
    mainWindow.getPropertyDockWidget()->setEnabled(true);
    mainWindow.getPropertyPanel()->setScene(scene);

    createWidgetDockWidget->setEnabled(true);
    createWidgetDockWidget->refreshRecent();

    mainWindow.setEditorMenuEnabled(true);

    // Make sure all the manipulators are in sync to matter what
    // this is there mainly for the situation when you switch to live preview, then change resolution, then switch
    // back to visual editing and all manipulators are of different size than they should be
    scene->updateFromWidgets();

    createActiveStateConnections();

    ceguiWidget->getView()->setFocus();
}

bool LayoutVisualMode::deactivate(MainWindow& mainWindow, bool editorDeactivated)
{
    disconnectActiveStateConnections();

    hierarchyDockWidget->setEnabled(false);
    mainWindow.getPropertyDockWidget()->setEnabled(false);
    mainWindow.getPropertyPanel()->setScene(nullptr);
    createWidgetDockWidget->setEnabled(false);

    mainWindow.setEditorMenuEnabled(false);

    return IEditMode::deactivate(mainWindow, editorDeactivated);
}

void LayoutVisualMode::setRootWidgetManipulator(LayoutManipulator* manipulator)
{
    // Remember selection
    std::set<QString> selectedPaths;
    std::set<LayoutManipulator*> selectedWidgets;
    scene->collectSelectedWidgets(selectedWidgets);
    for (LayoutManipulator* manipulator : selectedWidgets)
        selectedPaths.insert(manipulator->getWidgetPath());

    // Set new root
    auto oldRoot = getRootWidget();
    scene->setRootWidgetManipulator(manipulator);
    hierarchyDockWidget->setRootWidgetManipulator(manipulator);
    if (oldRoot)
    {
        CEGUIManager::ScopedOpenGLContext glGuard;
        CEGUI::WindowManager::getSingleton().destroyWindow(oldRoot);
    }

    // Restore selection
    scene->selectWidgetsByPaths(selectedPaths);
}

CEGUI::Window* LayoutVisualMode::getRootWidget() const
{
    auto manip = scene->getRootWidgetManipulator();
    return manip ? manip->getWidget() : nullptr;
}

void LayoutVisualMode::rebuildEditorMenu(QMenu* editorMenu)
{
    // Similar to the toolbar, includes the focus filter box action
    editorMenu->addAction(actionSelectParent);
    editorMenu->addSeparator();
    editorMenu->addAction(actionScreenshot);
    editorMenu->addAction(actionOpenScreenshotFolder);
    editorMenu->addSeparator();
    editorMenu->addAction(actionAlignHLeft);
    editorMenu->addAction(actionAlignHCenter);
    editorMenu->addAction(actionAlignHRight);
    editorMenu->addSeparator();
    editorMenu->addAction(actionAlignVTop);
    editorMenu->addAction(actionAlignVCenter);
    editorMenu->addAction(actionAlignVBottom);
    editorMenu->addSeparator();
    editorMenu->addAction(actionSnapGrid);
    editorMenu->addAction(actionAbsoluteMode);
    editorMenu->addAction(actionAbsoluteIntegerMode);
    if (auto app = qobject_cast<Application*>(qApp))
    {
        editorMenu->addAction(app->getAction("layout/show_anchors"));
        editorMenu->addAction(app->getAction("layout/show_lc_handles"));
    }
    editorMenu->addSeparator();
    editorMenu->addAction(actionNormalizePosition);
    editorMenu->addAction(actionNormalizeSize);
    editorMenu->addAction(actionRoundPosition);
    editorMenu->addAction(actionRoundSize);
    editorMenu->addSeparator();
    editorMenu->addAction(actionMoveBackward);
    editorMenu->addAction(actionMoveForward);
    editorMenu->addSeparator();
    editorMenu->addAction(actionFocusFilterBox);
    editorMenu->addAction(actionShowCode);
    editorMenu->addAction(actionZoomFit);
    editorMenu->addAction(actionZoomSelection);
}

void LayoutVisualMode::createActiveStateConnections()
{
    _activeStateConnections.push_back(connect(hierarchyDockWidget, &WidgetHierarchyDockWidget::deleteRequested, scene, &LayoutScene::deleteSelectedWidgets));
    _activeStateConnections.push_back(connect(actionScreenshot, &QAction::triggered, this, &LayoutVisualMode::takeScreenshot));
    _activeStateConnections.push_back(connect(actionOpenScreenshotFolder, &QAction::triggered, this, &LayoutVisualMode::openScreenshotFolder));
    _activeStateConnections.push_back(connect(actionSelectParent, &QAction::triggered, scene, &LayoutScene::selectParent));
    _activeStateConnections.push_back(connect(actionAlignHLeft, &QAction::triggered, [this]() { scene->alignSelectionHorizontally(CEGUI::HorizontalAlignment::Left); }));
    _activeStateConnections.push_back(connect(actionAlignHCenter, &QAction::triggered, [this]() { scene->alignSelectionHorizontally(CEGUI::HorizontalAlignment::Centre); }));
    _activeStateConnections.push_back(connect(actionAlignHRight, &QAction::triggered, [this]() { scene->alignSelectionHorizontally(CEGUI::HorizontalAlignment::Right); }));
    _activeStateConnections.push_back(connect(actionAlignVTop, &QAction::triggered, [this]() { scene->alignSelectionVertically(CEGUI::VerticalAlignment::Top); }));
    _activeStateConnections.push_back(connect(actionAlignVCenter, &QAction::triggered, [this]() { scene->alignSelectionVertically(CEGUI::VerticalAlignment::Centre); }));
    _activeStateConnections.push_back(connect(actionAlignVBottom, &QAction::triggered, [this]() { scene->alignSelectionVertically(CEGUI::VerticalAlignment::Bottom); }));
    _activeStateConnections.push_back(connect(actionNormalizePosition, &QAction::triggered, scene, &LayoutScene::normalizePositionOfSelectedWidgets));
    _activeStateConnections.push_back(connect(actionNormalizeSize, &QAction::triggered, scene, &LayoutScene::normalizeSizeOfSelectedWidgets));
    _activeStateConnections.push_back(connect(actionRoundPosition, &QAction::triggered, scene, &LayoutScene::roundPositionOfSelectedWidgets));
    _activeStateConnections.push_back(connect(actionRoundSize, &QAction::triggered, scene, &LayoutScene::roundSizeOfSelectedWidgets));
    _activeStateConnections.push_back(connect(actionMoveBackward, &QAction::triggered, [this]() { scene->moveSelectedWidgetsInParentWidgetLists(-1); }));
    _activeStateConnections.push_back(connect(actionMoveForward, &QAction::triggered, [this]() { scene->moveSelectedWidgetsInParentWidgetLists(+1); }));
    _activeStateConnections.push_back(connect(actionFocusFilterBox, &QAction::triggered, this, &LayoutVisualMode::focusPropertyInspectorFilterBox));
    _activeStateConnections.push_back(connect(actionZoomFit, &QAction::triggered, ceguiWidget, &CEGUIWidget::zoomToFit));
    _activeStateConnections.push_back(connect(actionZoomSelection, &QAction::triggered, this, &LayoutVisualMode::zoomToSelection));

    auto app = qobject_cast<Application*>(qApp);
    auto treeView = static_cast<WidgetHierarchyTreeView*>(hierarchyDockWidget->getTreeView());
    _activeStateConnections.push_back(connect(app->getAction("layout/copy_widget_path"), &QAction::triggered, treeView, &WidgetHierarchyTreeView::copySelectedWidgetPaths));
    _activeStateConnections.push_back(connect(app->getAction("layout/rename"), &QAction::triggered, treeView, &WidgetHierarchyTreeView::editSelectedWidgetName));
    _activeStateConnections.push_back(connect(app->getAction("layout/lock_widget"), &QAction::triggered, treeView, [treeView]() { treeView->setSelectedWidgetsLocked(true, false); }));
    _activeStateConnections.push_back(connect(app->getAction("layout/unlock_widget"), &QAction::triggered, treeView, [treeView]() { treeView->setSelectedWidgetsLocked(false, false); }));
    _activeStateConnections.push_back(connect(app->getAction("layout/recursively_lock_widget"), &QAction::triggered, treeView, [treeView]() { treeView->setSelectedWidgetsLocked(true, true); }));
    _activeStateConnections.push_back(connect(app->getAction("layout/recursively_unlock_widget"), &QAction::triggered, treeView, [treeView]() { treeView->setSelectedWidgetsLocked(false, true); }));
}

void LayoutVisualMode::focusPropertyInspectorFilterBox()
{
    auto mainWindow = qobject_cast<Application*>(qApp)->getMainWindow();
    mainWindow->getPropertyDockWidget()->show();
    mainWindow->getPropertyDockWidget()->raise();
    mainWindow->getPropertyPanel()->focusFilter();
}

bool LayoutVisualMode::cut()
{
    if (!copy()) return false;
    scene->deleteSelectedWidgets();
    return true;
}

bool LayoutVisualMode::copy()
{
    std::set<LayoutManipulator*> selectedWidgets;
    scene->collectSelectedWidgets(selectedWidgets);

    // We serialize only topmost selected widgets (and thus their entire hierarchies)
    LayoutManipulator::removeNestedManipulators(selectedWidgets);

    if (selectedWidgets.empty()) return false;

    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    for (LayoutManipulator* manipulator : selectedWidgets)
    {
        if (!CEGUIUtils::serializeWidget(*manipulator->getWidget(), stream, true))
            return false;
    }

    if (!bytes.size()) return false;

    QMimeData* mimeData = new QMimeData();
    mimeData->setData("application/x-ceed-widget-hierarchy-list", bytes);
    QApplication::clipboard()->setMimeData(mimeData);

    return true;
}

bool LayoutVisualMode::paste()
{
    const QMimeData* mimeData = QApplication::clipboard()->mimeData();
    if (!mimeData->hasFormat("application/x-ceed-widget-hierarchy-list")) return false;
    QByteArray bytes = mimeData->data("application/x-ceed-widget-hierarchy-list");
    if (bytes.size() <= 0) return false;

    std::set<LayoutManipulator*> selectedWidgets;
    scene->collectSelectedWidgets(selectedWidgets);

    // Multiple targets, we can't decide!
    if (selectedWidgets.size() > 1) return false;

    LayoutManipulator* target = selectedWidgets.empty() ? nullptr : *selectedWidgets.begin();
    // Paste into the root widget instead of replacing the whole layout
    if (!target) target = scene->getRootWidgetManipulator();
    if (target && !target->canAcceptChildren(1, true)) return false;

    _editor.getUndoStack()->push(new LayoutPasteCommand(*this, target ? target->getWidgetPath() : QString(), std::move(bytes)));

    return true;
}

bool LayoutVisualMode::duplicate()
{
    std::set<LayoutManipulator*> selectedWidgets;
    scene->collectSelectedWidgets(selectedWidgets);

    LayoutManipulator::removeNestedManipulators(selectedWidgets);

    if (selectedWidgets.empty()) return false;

    std::vector<LayoutDuplicateCommand::Record> records;

    QByteArray bytes;
    for (LayoutManipulator* manipulator : selectedWidgets)
    {
        auto parentManipulator = dynamic_cast<LayoutManipulator*>(manipulator->parentItem());

        // Can't duplicate the root
        if (!parentManipulator) continue;

        QDataStream stream(&bytes, QIODevice::WriteOnly);
        if (!CEGUIUtils::serializeWidget(*manipulator->getWidget(), stream, true))
            return false;

        if (!bytes.size()) continue;

        LayoutDuplicateCommand::Record rec;
        std::swap(rec.data, bytes);
        rec.name = manipulator->getWidgetName();
        rec.childIndex = manipulator->getWidgetIndexInParent();
        rec.parentPath = parentManipulator->getWidgetPath();

        records.push_back(std::move(rec));
    }

    if (!records.empty())
        _editor.getUndoStack()->push(new LayoutDuplicateCommand(*this, std::move(records)));

    return true;
}

bool LayoutVisualMode::deleteSelected()
{
    return scene->deleteSelectedWidgets();
}

void LayoutVisualMode::zoomIn()
{
    ceguiWidget->getView()->zoomIn();
}

void LayoutVisualMode::zoomOut()
{
    ceguiWidget->getView()->zoomOut();
}

void LayoutVisualMode::zoomReset()
{
    ceguiWidget->getView()->zoomReset();
}

void LayoutVisualMode::setSceneTransform(const QTransform& tfm)
{
    ceguiWidget->getView()->setTransform(tfm);
    ceguiWidget->updateZoomText();
}

// NB: paths must not contain children of any contained widget
bool LayoutVisualMode::moveWidgetsInHierarchy(const QStringList& paths, const LayoutManipulator* newParentManipulator, size_t newChildIndex)
{
    if (!newParentManipulator || paths.empty()) return false;

    const size_t childCount = newParentManipulator->getWidgetChildCount();
    if (newChildIndex > childCount)
        newChildIndex = childCount;
    if (auto parentWidget = newParentManipulator->getWidget();
        parentWidget && !dynamic_cast<const CEGUI::TabControl*>(parentWidget) && !dynamic_cast<const CEGUI::ScrollablePane*>(parentWidget))
        newChildIndex = std::max(newChildIndex, CEGUIUtils::minNormalChildIndex(*parentWidget));

    size_t addedChildCount = 0;
    for (const QString& widgetPath : paths)
    {
        auto manipulator = scene->getManipulatorByPath(widgetPath);
        if (!manipulator || manipulator == newParentManipulator) continue;
        auto oldParentManipulator = dynamic_cast<LayoutManipulator*>(manipulator->parentItem());
        if (oldParentManipulator && oldParentManipulator != newParentManipulator)
            ++addedChildCount;
    }

    if (addedChildCount > 0 && !newParentManipulator->canAcceptChildren(addedChildCount, true))
        return false;

    std::vector<LayoutMoveInHierarchyCommand::Record> records;
    std::unordered_set<QString> usedNames;

    for (const QString& widgetPath : paths)
    {
        auto manipulator = scene->getManipulatorByPath(widgetPath);
        if (!manipulator || manipulator == newParentManipulator) continue;

        auto oldParentManipulator = dynamic_cast<LayoutManipulator*>(manipulator->parentItem());

        // Only one root widget can exist, and it can't be reparented
        if (!oldParentManipulator) continue;

        const size_t oldChildIndex = manipulator->getWidgetIndexInParent();
        const QString oldWidgetName = manipulator->getWidgetName();
        QString suggestedName = oldWidgetName;

        if (newParentManipulator == oldParentManipulator)
        {
            // Already at the destination
            if (newChildIndex == oldChildIndex) continue;
        }
        else
        {
            // Prevent name clashes at the new parent
            // When a name clash occurs, we suggest a new name to the user and
            // ask them to confirm it/enter their own.
            // The tricky part is that we have to consider the other widget renames
            // too (in case we're reparenting and renaming more than one widget)
            // and we must prevent invalid names (i.e. containing "/")
            QString error;
            while (true)
            {
                // Get a name that's not used in the new parent, trying to keep
                // the suggested name (which is the same as the old widget name at
                // the beginning)
                QString tempName = CEGUIUtils::getUniqueChildWidgetName(*newParentManipulator->getWidget(), suggestedName);

                // If the name we got is the same as the one we wanted...
                if (tempName == suggestedName)
                {
                    // ...we need to check our own usedNames list too, in case
                    // another widget we're reparenting has got this name.
                    int counter = 2;
                    while (usedNames.find(suggestedName) != usedNames.end())
                    {
                        // When this happens, we simply add a numeric suffix to
                        // the suggested name. The result could theoretically
                        // collide in the new parent but it's OK because this
                        // is just a suggestion and will be checked again when
                        // the 'while' loops.
                        suggestedName = tempName + QString::number(counter);
                        ++counter;
                        error = QString("Widget name is in use by another widget being processed");
                    }

                    // If we had no collision, we can keep this name!
                    if (counter == 2) break;
                }
                else
                {
                    // The new parent had a child with that name already and so
                    // it gave us a new suggested name.
                    suggestedName = tempName;
                    error = "Widget name already exists in the new parent";
                }

                // Ask the user to confirm our suggested name or enter a new one.
                // We do this in a loop because we validate the user input.
                while (true)
                {
                    bool ok = false;
                    suggestedName = QInputDialog::getText(this, error,
                                                          "New name for '" + oldWidgetName + "':",
                                                          QLineEdit::Normal, suggestedName, &ok);

                    // Abort everything if the user cancels the dialog
                    if (!ok) return false;

                    // Validate the entered name
                    suggestedName = CEGUIUtils::getValidWidgetName(suggestedName);
                    if (!suggestedName.isEmpty()) break;
                    error = "Invalid name, please try again";
                }
            }
        }

        usedNames.insert(suggestedName);

        LayoutMoveInHierarchyCommand::Record rec;
        rec.oldParentPath = oldParentManipulator->getWidgetPath();
        rec.oldChildIndex = oldChildIndex;
        rec.newChildIndex = newChildIndex;
        rec.oldName = oldWidgetName;
        rec.newName = suggestedName;
        records.push_back(std::move(rec));
    }

    if (records.empty()) return false;

    getEditor().getUndoStack()->push(new LayoutMoveInHierarchyCommand(*this, std::move(records), newParentManipulator->getWidgetPath()));
    return true;
}

CEGUIGraphicsView* LayoutVisualMode::getView() const
{
    return ceguiWidget->getView();
}

// Retrieves a (cached) snap grid brush
const QBrush& LayoutVisualMode::getSnapGridBrush() const
{
    if (snapGridBrushValid) return snapGridBrush;

    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();

    auto snapGridX = settings->getEntryValue("layout/visual/snap_grid_x").toInt();
    auto snapGridY = settings->getEntryValue("layout/visual/snap_grid_y").toInt();
    QColor snapGridPointColour = settings->getEntryValue("layout/visual/snap_grid_point_colour").value<QColor>();
    QColor snapGridPointShadowColour = settings->getEntryValue("layout/visual/snap_grid_point_shadow_colour").value<QColor>();

    // If snap grid wasn't created yet or if it's parameters changed, create it anew!

    QPixmap texture(snapGridX, snapGridY);
    texture.fill(QColor(Qt::transparent));

    QPainter painter(&texture);
    painter.setPen(QPen(snapGridPointColour));
    painter.drawPoint(0, 0);
    painter.setPen(QPen(snapGridPointShadowColour));
    painter.drawPoint(1, 0);
    painter.drawPoint(1, 1);
    painter.drawPoint(0, 1);
    painter.end();

    snapGridBrush.setTexture(texture);

    snapGridBrushValid = true;

    return snapGridBrush;
}

bool LayoutVisualMode::isAbsoluteMode() const
{
    return actionAbsoluteMode ? actionAbsoluteMode->isChecked() : true;
}

bool LayoutVisualMode::isAbsoluteIntegerMode() const
{
    return actionAbsoluteIntegerMode ? actionAbsoluteIntegerMode->isChecked() : true;
}

bool LayoutVisualMode::isSnapGridEnabled() const
{
    return actionSnapGrid ? actionSnapGrid->isChecked() : false;
}

void LayoutVisualMode::takeScreenshot()
{
    if (!scene) return;

    QImage screenshot = scene->getCEGUIScreenshot();
    if (screenshot.isNull()) return;

    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();

    // Save to file

    if (settings->getEntryValue("cegui/screenshots/save", true).toBool())
    {
        // TODO: add project subfolder (need name), optional through settings
        const QDir dir(QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).filePath("CEED"));
        const QString fileName = QString("%1-%2x%3-%4.png")
                .arg(QFileInfo(getEditor().getFilePath()).baseName())
                .arg(static_cast<int>(scene->getContextWidth()))
                .arg(static_cast<int>(scene->getContextHeight()))
                .arg(QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss"));
        const QString filePath = dir.filePath(fileName);

        dir.mkpath(".");
        if (screenshot.save(filePath, "PNG", 50))
        {
            const auto action = settings->getEntryValue("cegui/screenshots/after_save_action").toInt();
            switch (action)
            {
                case 0: Utils::showInGraphicalShell(filePath); break;
                case 1: QDesktopServices::openUrl(QUrl::fromLocalFile(filePath)); break;
                default: break; // 2: do nothing
            }
        }
    }

    // Copy to clipboard
    // NB: here we alter screenshot data, so saving to file must happen before this

    // Oh... -_-
    // I'm not surprised there are wars and all that sh*t in the world.
    // How could it be otherwise if people at 2019 A.D. can't come to an agreement
    // about pasting images to applications. Is it really so hard or rarely used?
    // Here is a table of what I discovered on Windows. Not even tested other systems.
    // Ability to paste opaque / transparent image:
    //       Windows 8.1      | MS Word 2016 | MS Paint | GIMP 2.10.12 | Slack 4.0.0
    // --------------------------------------------------------------------------------
    // Qt setImageData        |   Opaque     |  Opaque  |     ---      |  Opaque
    // PNG                    | Transparent  |   ---    | Transparent  |   ---
    // Qt setImageData + PNG  |     ---      |  Opaque  | Transparent  |  Opaque
    // --------------------------------------------------------------------------------
    // Please, do something with it, if you can. In the meantime I leave here a couple of
    // settings that can be used to paste to different software.

    QMimeData* data = new QMimeData();

    const auto checkerWidth = settings->getEntryValue("cegui/background/checker_width").toInt();
    const auto checkerHeight = settings->getEntryValue("cegui/background/checker_height").toInt();
    const auto checkerFirstColour = settings->getEntryValue("cegui/background/first_colour").value<QColor>();
    const auto checkerSecondColour = settings->getEntryValue("cegui/background/second_colour").value<QColor>();
    const bool needChecker = settings->getEntryValue("cegui/screenshots/bg_checker", true).toBool();

    // Save PNG. It keeps transparency if checker background is not explicitly requested.

    if (needChecker)
        Utils::fillTransparencyWithChecker(screenshot, checkerWidth, checkerHeight, checkerFirstColour, checkerSecondColour);

    {
        QByteArray imageData;
        QBuffer buffer(&imageData);
        if (buffer.open(QIODevice::WriteOnly))
        {
            screenshot.save(&buffer, "PNG", 100);
            buffer.close();
        }

        data->setData("PNG", imageData);
    }

    // Save with Qt. On Windows it expands into a whole bunch of formats inside a clipboard,
    // and we can't access them here. Qt doesn't handle transparency, all transparent pixels
    // become black. We fill the background with a checker instead.

    if (settings->getEntryValue("cegui/screenshots/use_qt_setimage", true).toBool())
    {
        if (!needChecker)
            Utils::fillTransparencyWithChecker(screenshot, checkerWidth, checkerHeight, checkerFirstColour, checkerSecondColour);

        data->setImageData(screenshot);
    }

    QApplication::clipboard()->setMimeData(data);
}

void LayoutVisualMode::openScreenshotFolder()
{
    // TODO: add project subfolder (need name), optional through settings
    const QDir dir(QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).filePath("CEED"));
    if (!dir.exists()) dir.mkpath(".");
    Utils::showInGraphicalShell(dir.path());
}
