#include "src/ui/ResizableGraphicsView.h"
#include "src/ui/ResizableRectItem.h"
#include "src/ui/ResizingHandle.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include <qevent.h>
#include <qscrollbar.h>
#include <qlabel.h>
#include <algorithm>
#include <cmath>

ResizableGraphicsView::ResizableGraphicsView(QWidget *parent)
    : QGraphicsView(parent)
{
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();
    ctrlZoom = settings->getEntryValue("global/navigation/ctrl_zoom", true).toBool();

    // Reset to unreachable value
    lastDragScrollMousePosition.setX(-10000);
    lastDragScrollMousePosition.setY(-10000);

    helpLabel = new QLabel(this);
    auto fontCopy = helpLabel->font();
    fontCopy.setPointSize(10);
    helpLabel->setFont(fontCopy);
    // Uses explicit Window/WindowText roles so a parent view's Dark background role cannot override the stylesheet text colour
    helpLabel->setBackgroundRole(QPalette::Window);
    helpLabel->setForegroundRole(QPalette::WindowText);
    helpLabel->setStyleSheet("background: rgba(24, 24, 24, 200); color: #f0f0f0; padding: 6px 8px;");
    helpLabel->setVisible(false);
}

void ResizableGraphicsView::setTransform(const QTransform& transform)
{
    QGraphicsView::setTransform(transform);
    zoomFactor = transform.m11();

    const qreal scaleX = transform.m11();
    const qreal scaleY = transform.m22();

    // Handle scale change
    for (auto& item : scene()->items())
    {
        auto rectItem = dynamic_cast<ResizableRectItem*>(item);
        if (rectItem) rectItem->onScaleChanged(scaleX, scaleY);
    }
}

// Uses power-of-two steps even after fitting to the window
void ResizableGraphicsView::zoomIn()
{
    zoomTo(std::exp2(std::floor(std::log2(zoomFactor) + 1.001)));
}

void ResizableGraphicsView::zoomOut()
{
    zoomTo(std::exp2(std::ceil(std::log2(zoomFactor) - 1.001)));
}

void ResizableGraphicsView::zoomReset()
{
    zoomTo(1.0);
}

void ResizableGraphicsView::zoomTo(qreal factor)
{
    const qreal newFactor = std::clamp(factor, 0.125, 256.0);
    setTransform(QTransform::fromScale(newFactor, newFactor));
    emit zoomChanged(newFactor);
}

void ResizableGraphicsView::zoomToRect(const QRectF& sceneRect, qreal maxFactor)
{
    if (sceneRect.isEmpty()) return;

    // Leaves a small margin around sceneRect
    const QSizeF available = QSizeF(maximumViewportSize()) * 0.95;
    zoomTo(std::min({ available.width() / sceneRect.width(), available.height() / sceneRect.height(), maxFactor }));
    centerOn(sceneRect.center());
}

void ResizableGraphicsView::setHelpEnabled(bool enabled)
{
    _helpEnabled = enabled;
    if (!_helpEnabled) setHelpVisible(false);
}

void ResizableGraphicsView::setHelpText(const QString& text)
{
    if (helpLabel)
    {
        helpLabel->setText(text);
        helpLabel->adjustSize();
    }
}

void ResizableGraphicsView::setHelpVisible(bool show)
{
    if (helpLabel)
    {
        helpLabel->setVisible(_helpEnabled && show);
        emit helpOverlayVisibilityChanged(helpLabel->isVisible());
    }
}

bool ResizableGraphicsView::isHelpVisible() const
{
    return _helpEnabled && helpLabel && helpLabel->isVisible();
}

void ResizableGraphicsView::wheelEvent(QWheelEvent *event)
{
    if (wheelZoomEnabled && (!ctrlZoom || (event->modifiers() & Qt::ControlModifier)))
    {
        setTransformationAnchor(AnchorUnderMouse);
        setResizeAnchor(AnchorUnderMouse);

        if (event->angleDelta().y() > 0)
            zoomIn();
        else if (event->angleDelta().y() < 0)
            zoomOut();

        setTransformationAnchor(AnchorViewCenter);
        setResizeAnchor(AnchorViewCenter);

        return;
    }

    QGraphicsView::wheelEvent(event);
}

void ResizableGraphicsView::mousePressEvent(QMouseEvent *event)
{
    if (middleButtonDragScrollEnabled && event->buttons() == Qt::MiddleButton)
    {
        lastDragScrollMousePosition = event->pos();
        return;
    }

    QGraphicsView::mousePressEvent(event);
}

// When mouse is released in a resizable view, we have to go through all selected items
// and notify them of the release. This helps track undo movement and undo resize way easier.
void ResizableGraphicsView::mouseReleaseEvent(QMouseEvent *event)
{
    for (auto& selectedItem : scene()->selectedItems())
    {
        auto rectItem = dynamic_cast<ResizableRectItem*>(selectedItem);
        if (!rectItem)
        {
            // Process move/resize handles attached as children to our ResizableRectItem
            rectItem = dynamic_cast<ResizableRectItem*>(selectedItem->parentItem());
        }

        if (rectItem) rectItem->mouseReleaseEventSelected();
    }

    QGraphicsView::mouseReleaseEvent(event);
}

void ResizableGraphicsView::mouseMoveEvent(QMouseEvent *event)
{
    if (middleButtonDragScrollEnabled && event->buttons() == Qt::MiddleButton)
    {
        auto horizontal = horizontalScrollBar();
        horizontal->setSliderPosition(horizontal->sliderPosition() - (event->pos().x() - lastDragScrollMousePosition.x()));
        auto vertical = verticalScrollBar();
        vertical->setSliderPosition(vertical->sliderPosition() - (event->pos().y() - lastDragScrollMousePosition.y()));
        lastDragScrollMousePosition = event->pos();
        return;
    }

    QGraphicsView::mouseMoveEvent(event);
}

void ResizableGraphicsView::keyPressEvent(QKeyEvent* event)
{
    if (_helpEnabled && event->matches(QKeySequence::HelpContents))
    {
        setHelpVisible(!helpLabel->isVisible());
        event->accept();
        return;
    }

    QGraphicsView::keyPressEvent(event);
}
