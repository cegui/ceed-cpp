#include "src/ui/layout/WidgetTypeTreeWidget.h"
#include "src/ui/layout/WidgetTypes.h"
#include "src/cegui/CEGUIManager.h"
#include "qevent.h"
#include "qbuffer.h"

WidgetTypeTreeWidget::WidgetTypeTreeWidget(QWidget* parent)
    : QTreeWidget(parent)
{
    setDragEnabled(true);
}

void WidgetTypeTreeWidget::startDrag(Qt::DropActions /*supportedActions*/)
{
    if (currentItem() && WidgetTypes::drag(this, currentItem()->data(0, Qt::UserRole).toString()))
        emit widgetCreated();
}

bool WidgetTypeTreeWidget::viewportEvent(QEvent* event)
{
    if (event->type() == QEvent::ToolTip)
    {
        auto item = itemAt(static_cast<QHelpEvent*>(event)->pos());
        if (item && !item->data(0, Qt::UserRole).toString().isEmpty())
        {
            const QString fullWidgetType = item->data(0, Qt::UserRole).toString();

            QString tooltipText;
            if (fullWidgetType.endsWith("/TabButton"))
                tooltipText += "Can't render a preview as this is an autowidget, it requires a parent to be rendered.";
            else
            {
                if (fullWidgetType == "DefaultWindow")
                    tooltipText += "A basic widget container without its own graphics<br/>";
                else if (fullWidgetType == "DragContainer")
                    tooltipText += "A widget container that can be dragged in runtime<br/>";
                else if (fullWidgetType == "HorizontalLayoutContainer")
                    tooltipText += "A widget container that arranges its children horizontally<br/>";
                else if (fullWidgetType == "VerticalLayoutContainer")
                    tooltipText += "A widget container that arranges its children vertically<br/>";
                else if (fullWidgetType == "GridLayoutContainer")
                    tooltipText += "A widget container that arranges its children in a grid<br/>";

                try
                {
                    if (const QImage* preview = CEGUIManager::Instance().getWidgetPreviewImage(fullWidgetType))
                    {
                        QByteArray bytes;
                        QBuffer buffer(&bytes);
                        buffer.open(QIODevice::WriteOnly);
                        preview->save(&buffer, "PNG");
                        buffer.close();

                        tooltipText += QString("<img src=\"data:image/png;base64,%1\" />").arg(QString(bytes.toBase64()));
                    }
                    else
                    {
                        tooltipText += "This widget type has no skin and can't be previewed";
                    }
                }
                catch (const std::exception& e)
                {
                    tooltipText += e.what();
                }
            }

            item->setToolTip(0, QString("<small>Drag to the layout to create!</small><br/>%1").arg(tooltipText));
        }
    }

    return QTreeWidget::viewportEvent(event);
}
