#include "src/ui/layout/WidgetHierarchyDockWidget.h"
#include "ui_WidgetHierarchyDockWidget.h"
#include "src/editors/layout/LayoutVisualMode.h"
#include "src/ui/layout/WidgetHierarchyTreeModel.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/ui/layout/WidgetHierarchyItem.h"
#include <qundostack.h>
#include <qlineedit.h>
#include "qevent.h"

WidgetHierarchyDockWidget::WidgetHierarchyDockWidget(LayoutVisualMode& visualMode)
    : QDockWidget(&visualMode)
    , ui(new Ui::WidgetHierarchyDockWidget)
    , _visualMode(visualMode) // Parent may change so we store the mode pointer explicitly
{
    ui->setupUi(this);
    auto model = new WidgetHierarchyTreeModel(visualMode);
    model->setParent(this);
    ui->treeView->setModel(model);

    _filterEdit = new QLineEdit(this);
    _filterEdit->setObjectName("hierarchyFilter");
    _filterEdit->setPlaceholderText("Search widgets by name or type");
    _filterEdit->setClearButtonEnabled(true);
    ui->verticalLayout->insertWidget(0, _filterEdit);
    connect(_filterEdit, &QLineEdit::textChanged, this, &WidgetHierarchyDockWidget::applyFilter);

    // Repaints eye icons when undo/redo changes widget visibility
    connect(visualMode.getEditor().getUndoStack(), &QUndoStack::indexChanged, ui->treeView->viewport(), QOverload<>::of(&QWidget::update));
}

WidgetHierarchyDockWidget::~WidgetHierarchyDockWidget()
{
    delete ui;
}

void WidgetHierarchyDockWidget::setupContextMenu()
{
    ui->treeView->setupContextMenu();
}

// Sets the widget manipulator that is at the root of our observed hierarchy.
void WidgetHierarchyDockWidget::setRootWidgetManipulator(LayoutManipulator* root)
{
    _rootWidgetManipulator = root;
    refresh();
    ui->treeView->expandToDepth(0);
}

// Refreshes the entire hierarchy completely from scratch. Also synchronize selection.
void WidgetHierarchyDockWidget::refresh()
{
    static_cast<WidgetHierarchyTreeModel*>(ui->treeView->model())->setRootManipulator(_rootWidgetManipulator);
    if (!_filterEdit->text().isEmpty()) applyFilter();
    _visualMode.getScene()->onSelectionChanged();
}

// Returns true if the item or any item below it matches
static bool filterItem(QTreeView* view, const QStandardItem* item, const QString& text)
{
    // The tooltip contains the name and the type
    bool matches = item->toolTip().contains(text, Qt::CaseInsensitive);
    for (int i = 0; i < item->rowCount(); ++i)
        matches |= filterItem(view, item->child(i), text);

    view->setRowHidden(item->row(), item->parent() ? item->parent()->index() : QModelIndex(), !matches);
    if (matches && !text.isEmpty()) view->expand(item->index());
    return matches;
}

void WidgetHierarchyDockWidget::applyFilter()
{
    auto model = static_cast<WidgetHierarchyTreeModel*>(ui->treeView->model());
    for (int i = 0; i < model->rowCount(); ++i)
        filterItem(ui->treeView, model->item(i), _filterEdit->text());
}

QTreeView* WidgetHierarchyDockWidget::getTreeView() const
{
    return ui->treeView;
}

void WidgetHierarchyDockWidget::ignoreSelectionChangesInScene(bool ignore)
{
    _visualMode.getScene()->ignoreSelectionChanges(ignore);
}

void WidgetHierarchyDockWidget::keyReleaseEvent(QKeyEvent* event)
{
    // TODO: another way to check editing state in QTreeView?
    if (event->key() == Qt::Key_Delete && !dynamic_cast<QLineEdit*>(qApp->focusWidget()))
    {
        emit deleteRequested();
        return;
    }

    return QDockWidget::keyReleaseEvent(event);
}
