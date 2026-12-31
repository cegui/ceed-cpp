#include "src/ui/layout/WidgetTypes.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include <qdrag.h>
#include <qmimedata.h>
#include <qpainter.h>
#include <qsettings.h>
#include <utility>

namespace WidgetTypes
{

static const QString recentTypesKey = "createWidget/recent";
constexpr int maxRecentTypes = 8;

QIcon getIcon(const QString& widgetType)
{
    // The first match wins, so longer names come before the names they contain
    static const std::pair<const char*, const char*> icons[] =
    {
        { "gridlayout", "grid" }, { "verticallayout", "vbox" }, { "horizontallayout", "hbox" }, { "dragcontainer", "drag" },
        { "defaultwindow", "default" }, { "framewindow", "window" }, { "tabbutton", "button" }, { "tabcontrol", "tabs" },
        { "radio", "radio" }, { "checkbox", "checkbox" }, { "togglebutton", "checkbox" }, { "scrollbar", "scrollbar" },
        { "scrollable", "scrollpane" }, { "slider", "slider" }, { "progress", "progress" }, { "spinner", "spinner" },
        { "multiline", "multiline" }, { "combobox", "combobox" }, { "combodrop", "list" }, { "editbox", "editbox" },
        { "tree", "tree" }, { "multicolumn", "table" }, { "table", "table" }, { "listheader", "table" }, { "list", "list" },
        { "menu", "menu" }, { "popup", "menu" }, { "tooltip", "tooltip" }, { "image", "image" }, { "text", "text" },
        { "label", "text" }, { "title", "text" }, { "button", "button" }, { "window", "window" }
    };

    const QString name = widgetType.section('/', -1).toLower();
    for (const auto& pair : icons)
        if (name.contains(QLatin1String(pair.first)))
            return QIcon(QString(":/icons/widget_types/%1.png").arg(QLatin1String(pair.second)));
    return QIcon(":/icons/widget_types/default.png");
}

QStringList getRecent()
{
    return qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->value(recentTypesKey).toStringList();
}

bool drag(QWidget* source, const QString& widgetType)
{
    if (widgetType.isEmpty()) return false;

    auto mimeData = new QMimeData();
    mimeData->setData("application/x-ceed-widget-type", widgetType.toUtf8());

    QPixmap pixmap(75, 40);
    QPainter painter(&pixmap);
    painter.eraseRect(0, 0, 75, 40);
    painter.setBrush(Qt::DiagCrossPattern);
    painter.drawRect(0, 0, 74, 39);
    painter.end();

    auto drag = new QDrag(source);
    drag->setMimeData(mimeData);
    drag->setPixmap(pixmap);
    drag->setHotSpot(QPoint(0, 0));
    if (drag->exec(Qt::CopyAction) == Qt::IgnoreAction) return false;

    QStringList recent = getRecent();
    recent.removeAll(widgetType);
    recent.prepend(widgetType);
    qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->setValue(recentTypesKey, recent.mid(0, maxRecentTypes));
    return true;
}

}
