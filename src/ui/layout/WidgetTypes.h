#ifndef WIDGETTYPES_H
#define WIDGETTYPES_H

#include <qicon.h>
#include <qstringlist.h>

class QWidget;

// Helpers for lists of widget types like "TaharezLook/Button"
namespace WidgetTypes
{

QIcon getIcon(const QString& widgetType);
QStringList getRecent();

// Starts dragging widgetType into a layout and returns true if dropped
bool drag(QWidget* source, const QString& widgetType);

}

#endif // WIDGETTYPES_H
