#ifndef LAYOUTVISUALMODE_H
#define LAYOUTVISUALMODE_H

#include "src/editors/MultiModeEditor.h"
#include "qwidget.h"

// This is the layout visual editing mode

namespace CEGUI
{
    class Window;
}

class LayoutEditor;
class LayoutScene;
class LayoutManipulator;
class CEGUIWidget;
class CEGUIGraphicsView;
class CreateWidgetDockWidget;
class WidgetHierarchyDockWidget;
class LayoutCodePreview;
class QDockWidget;
class QToolBar;
class QMenu;
class QAction;

class LayoutVisualMode : public QWidget, public IEditMode
{
    Q_OBJECT

public:

    LayoutVisualMode(LayoutEditor& editor);
    virtual ~LayoutVisualMode() override;

    virtual void activate(MainWindow& mainWindow, bool editorActivated) override;
    virtual bool deactivate(MainWindow& mainWindow, bool editorDeactivated) override;

    void setRootWidgetManipulator(LayoutManipulator* manipulator);
    CEGUI::Window* getRootWidget() const;
    void rebuildEditorMenu(QMenu* editorMenu);

    bool cut();
    bool copy();
    bool paste();
    bool duplicate();
    bool deleteSelected();
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void setSceneTransform(const QTransform& tfm);
    bool moveWidgetsInHierarchy(const QStringList& paths, const LayoutManipulator* newParentManipulator, size_t newChildIndex);

    LayoutScene* getScene() const { return scene; }
    CEGUIGraphicsView* getView() const;
    CreateWidgetDockWidget* getCreateWidgetDockWidget() const { return createWidgetDockWidget; }
    WidgetHierarchyDockWidget* getHierarchyDockWidget() const { return hierarchyDockWidget; }
    QAction* getAbsoluteModeAction() const { return actionAbsoluteMode; }
    const QBrush& getSnapGridBrush() const;

    bool isAbsoluteMode() const;
    bool isAbsoluteIntegerMode() const;
    bool isSnapGridEnabled() const;

public slots:

    void takeScreenshot();
    void openScreenshotFolder();

protected:

    void initViewHelpText();
    void createActiveStateConnections();
    void focusPropertyInspectorFilterBox();
    QToolBar* createToolbar();
    void updateSelectionInfo();
    void zoomToSelection();

    mutable QBrush snapGridBrush;
    mutable bool snapGridBrushValid = false;

    LayoutScene* scene = nullptr;
    CEGUIWidget* ceguiWidget = nullptr;
    LayoutCodePreview* codePreview = nullptr;
    CreateWidgetDockWidget* createWidgetDockWidget = nullptr;
    WidgetHierarchyDockWidget* hierarchyDockWidget = nullptr;

    QAction* actionScreenshot = nullptr;
    QAction* actionOpenScreenshotFolder = nullptr;
    QAction* actionSelectParent = nullptr;
    QAction* actionAlignHLeft = nullptr;
    QAction* actionAlignHCenter = nullptr;
    QAction* actionAlignHRight = nullptr;
    QAction* actionAlignVTop = nullptr;
    QAction* actionAlignVCenter = nullptr;
    QAction* actionAlignVBottom = nullptr;
    QAction* actionNormalizePosition = nullptr;
    QAction* actionNormalizeSize = nullptr;
    QAction* actionRoundPosition = nullptr;
    QAction* actionRoundSize = nullptr;
    QAction* actionMoveBackward = nullptr;
    QAction* actionMoveForward = nullptr;
    QAction* actionAbsoluteMode = nullptr;
    QAction* actionAbsoluteIntegerMode = nullptr;
    QAction* actionSnapGrid = nullptr;
    QAction* actionFocusFilterBox = nullptr;
    QAction* actionShowCode = nullptr;
    QAction* actionZoomFit = nullptr;
    QAction* actionZoomSelection = nullptr;
};

#endif // LAYOUTVISUALMODE_H
