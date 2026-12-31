#include "src/ui/layout/WidgetTypeListWidget.h"
#include "src/ui/layout/WidgetTypes.h"
#include "src/cegui/CEGUIManager.h"

constexpr int hasPreviewRole = Qt::UserRole + 1;

WidgetTypeListWidget::WidgetTypeListWidget(QWidget* parent)
    : QListWidget(parent)
{
    setViewMode(IconMode);
    setMovement(Static);
    setResizeMode(Adjust);
    setUniformItemSizes(true);
    setIconSize(QSize(96, 54));
    setGridSize(QSize(114, 84));
    setTextElideMode(Qt::ElideMiddle);
    setDragEnabled(true);

    // Renders one widget preview per event-loop turn to keep the UI responsive
    connect(&_previewTimer, &QTimer::timeout, this, &WidgetTypeListWidget::renderNextPreview);
}

void WidgetTypeListWidget::setTypes(const QStringList& types)
{
    clear();
    for (const QString& type : types)
    {
        auto item = new QListWidgetItem(WidgetTypes::getIcon(type), type.section('/', -1), this);
        item->setData(Qt::UserRole, type);
        item->setToolTip(type);
    }
    if (isVisible()) _previewTimer.start();
}

void WidgetTypeListWidget::setFilter(const QString& text)
{
    for (int i = 0; i < count(); ++i)
        item(i)->setHidden(!item(i)->data(Qt::UserRole).toString().contains(text, Qt::CaseInsensitive));
    if (isVisible()) _previewTimer.start();
}

void WidgetTypeListWidget::showEvent(QShowEvent* event)
{
    QListWidget::showEvent(event);
    _previewTimer.start();
}

void WidgetTypeListWidget::renderNextPreview()
{
    for (int i = 0; isVisible() && i < count(); ++i)
    {
        QListWidgetItem* const current = item(i);
        if (current->isHidden() || current->data(hasPreviewRole).toBool()) continue;

        current->setData(hasPreviewRole, true);
        const QString type = current->data(Qt::UserRole).toString();
        if (!type.contains('/') || type.endsWith("/TabButton")) continue; // Skips unskinned widgets and TabButton autowidgets that require a parent

        try
        {
            if (const QImage* preview = CEGUIManager::Instance().getWidgetPreviewImage(type))
                current->setIcon(QPixmap::fromImage(preview->scaled(iconSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        }
        catch (const std::exception&) {} // Keeps the fallback type icon if preview rendering throws
        return;
    }
    _previewTimer.stop();
}

void WidgetTypeListWidget::startDrag(Qt::DropActions /*supportedActions*/)
{
    if (currentItem() && WidgetTypes::drag(this, currentItem()->data(Qt::UserRole).toString()))
        emit widgetCreated();
}
