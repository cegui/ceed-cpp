#ifndef WIDGETHIERARCHYTREEVIEW_H
#define WIDGETHIERARCHYTREEVIEW_H

#include "qtreeview.h"

// The actual widget hierarchy tree widget - what a horrible name

class LayoutManipulator;
class WidgetHierarchyDockWidget;

class WidgetHierarchyTreeView : public QTreeView
{
    Q_OBJECT

public:

    WidgetHierarchyTreeView(QWidget* parent = nullptr);

    void setupContextMenu();

public slots:

    void copySelectedWidgetPaths();
    void editSelectedWidgetName();
    void expandChildrenOfSelected();
    void collapseChildrenOfSelected();
    void setSelectedWidgetsLocked(bool locked, bool recursive);

protected:

    friend class WidgetHierarchyDelegate;

    LayoutManipulator* getManipulatorFromIndex(const QModelIndex& index) const;
    WidgetHierarchyDockWidget* getDockWidget() const;

    virtual void selectionChanged(const QItemSelection& selected, const QItemSelection& deselected) override;
    virtual void contextMenuEvent(QContextMenuEvent* event) override;
    virtual void mousePressEvent(QMouseEvent* event) override;
    virtual void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool clickStateIcon(const QMouseEvent& event);

    QMenu* contextMenu = nullptr;
    QAction* actionCopyWidgetPath = nullptr;
    QAction* actionRename = nullptr;
    QAction* actionLockWidget = nullptr;
    QAction* actionUnlockWidget = nullptr;
    QAction* actionLockWidgetRecursively = nullptr;
    QAction* actionUnlockWidgetRecursively = nullptr;
    QAction* actionExpandChildren = nullptr;
    QAction* actionCollapseChildren = nullptr;
};

#endif // WIDGETHIERARCHYTREEVIEW_H
