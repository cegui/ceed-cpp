#ifndef WIDGETTYPELISTWIDGET_H
#define WIDGETTYPELISTWIDGET_H

#include <qlistwidget.h>
#include <qtimer.h>

// Grid of widget types with previews
class WidgetTypeListWidget : public QListWidget
{
    Q_OBJECT

public:

    WidgetTypeListWidget(QWidget* parent = nullptr);

    void setTypes(const QStringList& types);
    void setFilter(const QString& text);

signals:

    void widgetCreated();

protected:

    virtual void startDrag(Qt::DropActions supportedActions) override;
    virtual void showEvent(QShowEvent* event) override;

    void renderNextPreview();

    QTimer _previewTimer;
};

#endif // WIDGETTYPELISTWIDGET_H
