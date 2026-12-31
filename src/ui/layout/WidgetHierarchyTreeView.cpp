#include "src/ui/layout/WidgetHierarchyTreeView.h"
#include "src/ui/layout/WidgetHierarchyItem.h"
#include "src/ui/layout/WidgetHierarchyDockWidget.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/ResizingHandle.h"
#include "src/editors/layout/LayoutVisualMode.h"
#include "src/util/Settings.h"
#include "src/util/SettingsCategory.h"
#include "src/Application.h"
#include "qmenu.h"
#include "qevent.h"
#include "qstandarditemmodel.h"
#include "qclipboard.h"
#include <qmimedata.h>
#include <qproxystyle.h>
#include <qstyleditemdelegate.h>
#include <qstylefactory.h>
#include <qpainter.h>
#include <qtooltip.h>
#include <CEGUI/Window.h>
#include <set>

class DropIndicatorStyle : public QProxyStyle
{
public:

    DropIndicatorStyle(QStyle* baseStyle = nullptr) : QProxyStyle(baseStyle) {}

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const
    {
        if (element == QStyle::PE_IndicatorItemViewItemDrop)
        {
            painter->setRenderHint(QPainter::Antialiasing, true);

            if (option->rect.height() == 0)
            {
                painter->setPen(QPen(option->palette.color(QPalette::Text), 2));
                painter->setBrush(option->palette.color(QPalette::Text));

                painter->drawEllipse(option->rect.topLeft(), 2, 2);
                painter->drawLine(QPoint(option->rect.topLeft().x() + 2, option->rect.topLeft().y()), option->rect.topRight());
            }
            else
            {
                // Otherwise (drop into an item) we intentionally draw nothing, because
                // tree view draws a selected background for that item. We can draw
                // here something with a meaning of inserting as a child in a future.
            }
        }
        else
        {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }
};

// Draws an eye and a lock at the right side of each row
class WidgetHierarchyDelegate : public QStyledItemDelegate
{
public:

    WidgetHierarchyDelegate(WidgetHierarchyTreeView& view) : QStyledItemDelegate(&view), _view(view) {}

    static QRect getLockRect(const QRect& row) { return QRect(row.right() - 20, row.top() + (row.height() - 16) / 2, 16, 16); }
    static QRect getEyeRect(const QRect& row) { return getLockRect(row).translated(-20, 0); }

    virtual void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        // Draws the row background and elides the label to leave space for the eye and lock icons
        QStyleOptionViewItem background(option);
        initStyleOption(&background, index);
        background.features &= ~QStyleOptionViewItem::HasCheckIndicator;
        background.text = option.fontMetrics.elidedText(background.text, Qt::ElideRight, getEyeRect(option.rect).left() - option.rect.left() - 28);
        _view.style()->drawControl(QStyle::CE_ItemViewItem, &background, painter, &_view);

        const LayoutManipulator* manipulator = _view.getManipulatorFromIndex(index);
        if (!manipulator) return;

        // Draws visible/unlocked icons only on hover to reduce visual noise
        const bool isHovered = option.state & QStyle::State_MouseOver;
        const bool isVisible = manipulator->getWidget()->isVisible();
        const bool isLocked = (index.data(Qt::CheckStateRole) == Qt::Checked);
        const auto mode = (option.state & QStyle::State_Selected) ? QIcon::Selected : QIcon::Normal;
        if (isHovered || !isVisible)
            QIcon(isVisible ? ":/icons/layout_editing/eye.png" : ":/icons/layout_editing/eye_off.png").paint(painter, getEyeRect(option.rect), Qt::AlignCenter, mode);
        if (isHovered || isLocked)
            QIcon(isLocked ? ":/icons/layout_editing/manipulator_locked.png" : ":/icons/layout_editing/manipulator_unlocked.png").paint(painter, getLockRect(option.rect), Qt::AlignCenter, mode);
    }

    virtual QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const QSize size = QStyledItemDelegate::sizeHint(option, index);
        return QSize(size.width(), std::max(size.height(), 22));
    }

    virtual bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option, const QModelIndex& index) override
    {
        if (event->type() == QEvent::ToolTip && getEyeRect(option.rect).contains(event->pos()))
            QToolTip::showText(event->globalPos(), "Visible: shows or hides the widget, also in the game", view);
        else if (event->type() == QEvent::ToolTip && getLockRect(option.rect).contains(event->pos()))
            QToolTip::showText(event->globalPos(), "Locked: the widget can't be moved or resized in the editor", view);
        else
            return QStyledItemDelegate::helpEvent(event, view, option, index);
        return true;
    }

protected:

    WidgetHierarchyTreeView& _view;
};

WidgetHierarchyTreeView::WidgetHierarchyTreeView(QWidget* parent)
    : QTreeView(parent)
{
    // Creates a fresh Fusion base style because QWidget::style() returns the application stylesheet wrapper
    auto dropStyle = new DropIndicatorStyle(QStyleFactory::create("Fusion"));
    dropStyle->setParent(this);
    setStyle(dropStyle);

    setItemDelegate(new WidgetHierarchyDelegate(*this));
    setMouseTracking(true);
}

// Toggles the eye or the lock at the mouse position
bool WidgetHierarchyTreeView::clickStateIcon(const QMouseEvent& event)
{
    if (event.button() != Qt::LeftButton) return false;

    const QModelIndex index = indexAt(event.pos());
    LayoutManipulator* manipulator = index.isValid() ? getManipulatorFromIndex(index) : nullptr;
    if (!manipulator) return false;

    if (WidgetHierarchyDelegate::getEyeRect(visualRect(index)).contains(event.pos()))
        getDockWidget()->getVisualMode().getScene()->toggleWidgetVisible(manipulator);
    else if (WidgetHierarchyDelegate::getLockRect(visualRect(index)).contains(event.pos()))
        static_cast<WidgetHierarchyItem*>(static_cast<QStandardItemModel*>(model())->itemFromIndex(index))->setLocked(index.data(Qt::CheckStateRole) != Qt::Checked);
    else
        return false;
    return true;
}

void WidgetHierarchyTreeView::mousePressEvent(QMouseEvent* event)
{
    if (!clickStateIcon(*event)) QTreeView::mousePressEvent(event);
}

void WidgetHierarchyTreeView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (!clickStateIcon(*event)) QTreeView::mouseDoubleClickEvent(event);
}

WidgetHierarchyDockWidget* WidgetHierarchyTreeView::getDockWidget() const
{
    return static_cast<WidgetHierarchyDockWidget*>(parentWidget()->parentWidget());
}

void WidgetHierarchyTreeView::setupContextMenu()
{
    setContextMenuPolicy(Qt::DefaultContextMenu);

    Application* app = qobject_cast<Application*>(qApp);

    // Global layout actions are connected by LayoutVisualMode only while this editor is active
    actionCopyWidgetPath = app->getAction("layout/copy_widget_path");
    actionRename = app->getAction("layout/rename");
    actionLockWidget = app->getAction("layout/lock_widget");
    actionUnlockWidget = app->getAction("layout/unlock_widget");
    actionLockWidgetRecursively = app->getAction("layout/recursively_lock_widget");
    actionUnlockWidgetRecursively = app->getAction("layout/recursively_unlock_widget");

    actionExpandChildren = new QAction("Expand Children", this);
    connect(actionExpandChildren, &QAction::triggered, this, &WidgetHierarchyTreeView::expandChildrenOfSelected);

    actionCollapseChildren = new QAction("Collapse Children", this);
    connect(actionCollapseChildren, &QAction::triggered, this, &WidgetHierarchyTreeView::collapseChildrenOfSelected);

    contextMenu = new QMenu(this);
}

static void collectSelectedPathsInTreeOrder(const QStandardItem* parent, const QItemSelectionModel* selection, QStringList& paths)
{
    for (int row = 0; row < parent->rowCount(); ++row)
    {
        auto item = static_cast<WidgetHierarchyItem*>(parent->child(row));
        if (selection->isSelected(item->index()) && item->getManipulator())
            paths.append(item->getManipulator()->getWidgetPath());
        collectSelectedPathsInTreeOrder(item, selection, paths);
    }
}

void WidgetHierarchyTreeView::copySelectedWidgetPaths()
{
    auto selection = selectionModel();
    if (!selection || !selection->hasSelection()) return;

    QStringList paths;
    collectSelectedPathsInTreeOrder(static_cast<QStandardItemModel*>(model())->invisibleRootItem(), selection, paths);
    if (paths.empty()) return;

    QApplication::clipboard()->setText(paths.join("\n"));
}

void WidgetHierarchyTreeView::editSelectedWidgetName()
{
    auto selection = selectedIndexes();
    if (selection.empty()) return;

    setCurrentIndex(selection[0]);
    edit(selection[0]);
}

void WidgetHierarchyTreeView::expandChildrenOfSelected()
{
    auto selection = selectedIndexes();
    for (const auto& index : selection)
        expandRecursively(index, 1);
}

void WidgetHierarchyTreeView::collapseChildrenOfSelected()
{
    auto selection = selectedIndexes();
    for (const auto& index : selection)
        for (int i = 0; i < model()->rowCount(index); ++i)
            collapse(model()->index(i, 0, index));
}

void WidgetHierarchyTreeView::setSelectedWidgetsLocked(bool locked, bool recursive)
{
    auto selection = selectedIndexes();
    if (selection.empty()) return;

    auto scene = getDockWidget()->getVisualMode().getScene();
    scene->beginBatchSelection();
    for (const auto& index : selection)
    {
        auto item = static_cast<WidgetHierarchyItem*>(static_cast<QStandardItemModel*>(model())->itemFromIndex(index));
        if (item->getManipulator())
            item->setLocked(locked, recursive);
    }
    scene->endBatchSelection();
}

LayoutManipulator* WidgetHierarchyTreeView::getManipulatorFromIndex(const QModelIndex& index) const
{
    auto item = static_cast<QStandardItemModel*>(model())->itemFromIndex(index);

    auto widgetItem = dynamic_cast<WidgetHierarchyItem*>(item);
    if (!widgetItem) return nullptr;

    QString manipulatorPath = widgetItem->data(Qt::UserRole).toString();
    if (manipulatorPath.isEmpty()) return nullptr;

    WidgetHierarchyDockWidget* widget = getDockWidget();
    return widget->getVisualMode().getScene()->getManipulatorByPath(manipulatorPath);
}

// Synchronizes tree selection with scene selection
void WidgetHierarchyTreeView::selectionChanged(const QItemSelection& selected, const QItemSelection& deselected)
{
    QTreeView::selectionChanged(selected, deselected);

    // We are running synchronization the other way, this prevents infinite loops and recursion
    WidgetHierarchyDockWidget* widget = dynamic_cast<WidgetHierarchyDockWidget*>(parentWidget()->parentWidget());
    if (!widget || widget->isIgnoringSelectionChanges()) return;

    widget->ignoreSelectionChangesInScene(true);

    // We can't use incremental selected & deselected data because some manipulators may be
    // selected via their handles. We must explicitly deselect them, since TreeView knows nothing
    // about handles and will not add these manipulators to 'deselected'.
    std::set<LayoutManipulator*> newSelectedManipulators;
    for (auto& index : selectionModel()->selectedIndexes())
    {
        auto manipulator = getManipulatorFromIndex(index);
        if (manipulator) newSelectedManipulators.insert(manipulator);
    }

    auto scene = widget->getVisualMode().getScene();
    scene->beginBatchSelection();

    std::set<LayoutManipulator*> oldSelectedManipulators;
    scene->collectSelectedWidgets(oldSelectedManipulators);
    for (LayoutManipulator* manipulator : oldSelectedManipulators)
    {
        if (newSelectedManipulators.find(manipulator) == newSelectedManipulators.cend())
        {
            if (manipulator->isSelected())
                manipulator->setSelected(false);
            else
                manipulator->deselectAllHandles();
        }
    }

    for (auto manipulator : newSelectedManipulators)
    {
        manipulator->ensureTabVisible();
        manipulator->setSelected(true);
    }

    scene->endBatchSelection();
    widget->ignoreSelectionChangesInScene(false);
}

static void collectDescendantLockState(const QStandardItem* parent, bool& hasUnlocked, bool& hasLocked)
{
    for (int row = 0; row < parent->rowCount(); ++row)
    {
        const auto* child = static_cast<const WidgetHierarchyItem*>(parent->child(row));
        if (child->getManipulator())
        {
            if (child->data(Qt::CheckStateRole) == Qt::Checked)
                hasLocked = true;
            else
                hasUnlocked = true;
        }
        if (hasUnlocked && hasLocked) return;
        collectDescendantLockState(child, hasUnlocked, hasLocked);
        if (hasUnlocked && hasLocked) return;
    }
}

void WidgetHierarchyTreeView::contextMenuEvent(QContextMenuEvent* event)
{
    if (!contextMenu) return;

    const auto selection = selectedIndexes();
    auto* itemModel = static_cast<QStandardItemModel*>(model());
    auto* app = qobject_cast<Application*>(qApp);
    auto* mainWindow = app->getMainWindow();
    auto* scene = getDockWidget()->getVisualMode().getScene();

    bool hasWidgetSelection = false;
    bool hasRootSelected = false;
    bool canExpandChildren = false;
    bool canCollapseChildren = false;
    bool canLock = false;
    bool canUnlock = false;
    bool canLockRecursively = false;
    bool canUnlockRecursively = false;
    LayoutManipulator* singleSelected = nullptr;
    size_t selectedWidgetCount = 0;

    for (const QModelIndex& index : selection)
    {
        const auto* item = dynamic_cast<const WidgetHierarchyItem*>(itemModel->itemFromIndex(index));
        LayoutManipulator* manipulator = item ? item->getManipulator() : nullptr;
        if (!manipulator) continue;

        hasWidgetSelection = true;
        ++selectedWidgetCount;
        singleSelected = manipulator;
        if (!manipulator->parentItem())
            hasRootSelected = true;

        if (item->data(Qt::CheckStateRole) == Qt::Checked)
            canUnlock = true;
        else
            canLock = true;

        collectDescendantLockState(item, canLockRecursively, canUnlockRecursively);

        const int childCount = itemModel->rowCount(index);
        if (childCount > 0)
        {
            if (!isExpanded(index))
                canExpandChildren = true;
            for (int i = 0; i < childCount; ++i)
            {
                const QModelIndex childIndex = itemModel->index(i, 0, index);
                if (itemModel->rowCount(childIndex) > 0)
                {
                    if (isExpanded(childIndex))
                        canCollapseChildren = true;
                    else
                        canExpandChildren = true;
                }
            }
        }
    }

    const bool canRename = (selectedWidgetCount == 1) && singleSelected->getWidget() && !singleSelected->getWidget()->isAutoWindow();
    const bool canDuplicate = hasWidgetSelection && !hasRootSelected;

    const QMimeData* mimeData = QApplication::clipboard()->mimeData();
    const bool hasClipboardWidgets = mimeData && mimeData->hasFormat("application/x-ceed-widget-hierarchy-list")
            && !mimeData->data("application/x-ceed-widget-hierarchy-list").isEmpty();
    LayoutManipulator* pasteTarget = (selectedWidgetCount == 1) ? singleSelected : scene->getRootWidgetManipulator();
    const bool canPaste = hasClipboardWidgets && selectedWidgetCount <= 1 && (!pasteTarget || pasteTarget->canAcceptChildren(1, false));

    // Rebuild the menu so only applicable actions are shown without hiding shared actions in menus or toolbars
    contextMenu->clear();
    auto addGroup = [this](std::initializer_list<QAction*> actions)
    {
        bool addedAny = false;
        for (QAction* action : actions)
        {
            if (!action) continue;
            if (!addedAny && !contextMenu->isEmpty())
                contextMenu->addSeparator();
            contextMenu->addAction(action);
            addedAny = true;
        }
    };

    addGroup({ canRename ? actionRename : nullptr });
    addGroup({
        canExpandChildren ? actionExpandChildren : nullptr,
        canCollapseChildren ? actionCollapseChildren : nullptr
    });
    addGroup({
        canLock ? actionLockWidget : nullptr,
        canUnlock ? actionUnlockWidget : nullptr,
        canLockRecursively ? actionLockWidgetRecursively : nullptr,
        canUnlockRecursively ? actionUnlockWidgetRecursively : nullptr
    });
    addGroup({
        hasWidgetSelection ? mainWindow->getActionCut() : nullptr,
        hasWidgetSelection ? mainWindow->getActionCopy() : nullptr,
        hasWidgetSelection ? actionCopyWidgetPath : nullptr,
        canPaste ? mainWindow->getActionPaste() : nullptr,
        canDuplicate ? mainWindow->getActionDuplicate() : nullptr,
        hasWidgetSelection ? mainWindow->getActionDeleteSelected() : nullptr
    });

    if (!contextMenu->isEmpty())
        contextMenu->exec(event->globalPos());
}
