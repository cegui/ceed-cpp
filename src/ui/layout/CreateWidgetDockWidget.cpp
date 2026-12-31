#include "src/ui/layout/CreateWidgetDockWidget.h"
#include "src/cegui/CEGUIManager.h"
#include "ui_CreateWidgetDockWidget.h"
#include "src/ui/layout/WidgetTypeListWidget.h"
#include "src/ui/layout/WidgetTypes.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include <qlineedit.h>
#include <qsettings.h>
#include <qtoolbutton.h>

static const QString gridViewKey = "createWidget/grid";

CreateWidgetDockWidget::CreateWidgetDockWidget(QWidget *parent) :
    QDockWidget(parent),
    ui(new Ui::CreateWidgetDockWidget)
{
    ui->setupUi(this);
    ui->tree->setHeaderHidden(true);

    _filterEdit = new QLineEdit(this);
    _filterEdit->setObjectName("createWidgetFilter");
    _filterEdit->setPlaceholderText("Search widget types");
    _filterEdit->setClearButtonEnabled(true);

    _gridButton = new QToolButton(this);
    _gridButton->setObjectName("createWidgetGrid");
    _gridButton->setIcon(QIcon(":/icons/layout_editing/view_grid.png"));
    _gridButton->setToolTip("Show previews");
    _gridButton->setCheckable(true);
    _gridButton->setAutoRaise(true);

    auto topLayout = new QHBoxLayout();
    topLayout->addWidget(_filterEdit, 1);
    topLayout->addWidget(_gridButton);
    ui->verticalLayout->insertLayout(0, topLayout);

    _grid = new WidgetTypeListWidget(this);
    ui->verticalLayout->addWidget(_grid);

    auto settings = qobject_cast<Application*>(qApp)->getSettings()->getQSettings();
    _gridButton->setChecked(settings->value(gridViewKey, false).toBool());
    setGridView(_gridButton->isChecked());
    connect(_gridButton, &QToolButton::toggled, this, [this, settings](bool checked)
    {
        settings->setValue(gridViewKey, checked);
        setGridView(checked);
    });

    connect(_filterEdit, &QLineEdit::textChanged, this, &CreateWidgetDockWidget::applyFilter);

    // Queues the refresh so it runs after the drag operation finishes using the item
    connect(ui->tree, &WidgetTypeTreeWidget::widgetCreated, this, &CreateWidgetDockWidget::refreshRecent, Qt::QueuedConnection);
    connect(_grid, &WidgetTypeListWidget::widgetCreated, this, &CreateWidgetDockWidget::refreshRecent, Qt::QueuedConnection);
}

CreateWidgetDockWidget::~CreateWidgetDockWidget()
{
    delete ui;
}

void CreateWidgetDockWidget::populate()
{
    ui->tree->clear();
    _types.clear();

    _recentItem = new QTreeWidgetItem(ui->tree, { "Recently used" });
    _recentItem->setFlags(Qt::ItemIsEnabled);

    std::map<QString, QStringList> widgetsBySkin;
    CEGUIManager::Instance().getAvailableWidgetsBySkin(widgetsBySkin);

    for (auto& pair : widgetsBySkin)
    {
        QTreeWidgetItem* skinItem;
        if (pair.first == "__no_skin__")
        {
            skinItem = ui->tree->invisibleRootItem();
        }
        else
        {
            skinItem = new QTreeWidgetItem();
            skinItem->setText(0, pair.first);

            // This makes sure the skin item isn't draggable
            skinItem->setFlags(Qt::ItemIsEnabled);
            ui->tree->addTopLevelItem(skinItem);
        }

        // skinItem now represents the skin node, we add all widgets in that skin to it
        for (auto& widget : pair.second)
        {
            auto widgetItem = new QTreeWidgetItem();
            widgetItem->setText(0, widget);
            const QString type = (pair.first == "__no_skin__") ? widget : (pair.first + '/' + widget);
            widgetItem->setData(0, Qt::UserRole, type);
            widgetItem->setIcon(0, WidgetTypes::getIcon(type));
            skinItem->addChild(widgetItem);
            _types.append(type);
        }
    }

    refreshRecent();
}

void CreateWidgetDockWidget::refreshRecent()
{
    if (!_recentItem) return;

    // Skips recently used widget types whose skin is not loaded in this project
    QStringList types;
    for (const QString& type : WidgetTypes::getRecent())
        if (_types.contains(type)) types.append(type);

    qDeleteAll(_recentItem->takeChildren());
    for (const QString& type : types)
    {
        const QString skin = type.contains('/') ? QString(" (%1)").arg(type.section('/', 0, 0)) : QString();
        auto item = new QTreeWidgetItem(_recentItem, { type.section('/', -1) + skin });
        item->setData(0, Qt::UserRole, type);
        item->setIcon(0, WidgetTypes::getIcon(type));
    }
    _recentItem->setExpanded(true);

    for (const QString& type : _types)
        if (!types.contains(type)) types.append(type);
    _grid->setTypes(types);

    applyFilter();
}

void CreateWidgetDockWidget::applyFilter()
{
    const QString text = _filterEdit->text();
    _grid->setFilter(text);

    for (int i = 0; i < ui->tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* item = ui->tree->topLevelItem(i);
        const QString type = item->data(0, Qt::UserRole).toString();
        bool visible = !type.isEmpty() && type.contains(text, Qt::CaseInsensitive);
        for (int j = 0; j < item->childCount(); ++j)
        {
            const bool matches = item->child(j)->data(0, Qt::UserRole).toString().contains(text, Qt::CaseInsensitive);
            item->child(j)->setHidden(!matches);
            visible |= matches;
        }
        item->setHidden(!visible);
        if (item != _recentItem && !text.isEmpty()) item->setExpanded(visible);
    }
}

void CreateWidgetDockWidget::setGridView(bool enabled)
{
    ui->tree->setVisible(!enabled);
    _grid->setVisible(enabled);
}
