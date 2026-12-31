#include "src/cegui/CEGUIManipulator.h"
#include "src/ui/layout/PropertyPanel.h"
#include "src/cegui/CEGUIUtils.h"
#include "src/cegui/CEGUIManager.h"
#include "src/cegui/QtnPropertyUVector2.h"
#include "src/cegui/QtnPropertyUVector3.h"
#include "src/cegui/QtnPropertyUSize.h"
#include "src/cegui/QtnPropertyURect.h"
#include "src/cegui/QtnPropertyUBox.h"
#include "src/cegui/QtnPropertyColourRect.h"
#include "src/cegui/QtnPropertyGlmVec2.h"
#include "src/cegui/QtnProperty2DRotation.h"
#include "src/cegui/QtnPropertySizef.h"
#include "src/cegui/QtnPropertyRectf.h"
#include "src/ui/CEGUIGraphicsScene.h"
#include "src/util/Settings.h"
#include "src/Application.h"
#include <qgraphicsscene.h>
#include <qpainter.h>
#include <qmessagebox.h>
#include <qsettings.h>
#include <qhash.h>
#include <CEGUI/widgets/TabControl.h>
#include <CEGUI/widgets/ScrollablePane.h>
#include <CEGUI/widgets/ScrolledContainer.h>
#include <CEGUI/widgets/GridLayoutContainer.h>
#include <CEGUI/WindowManager.h>
#include <CEGUI/GUIContext.h>
#include <CEGUI/CoordConverter.h>
#include "QtnProperty/PropertySet.h"
#include "QtnProperty/Core/PropertyQString.h"
#include "QtnProperty/Core/PropertyBool.h"
#include "QtnProperty/Core/PropertyInt.h"
#include "QtnProperty/Core/PropertyUInt.h"
#include "QtnProperty/Core/PropertyFloat.h"
#include "QtnProperty/Core/PropertyDouble.h"
#include "QtnProperty/Core/PropertyEnum.h"
#include "QtnProperty/PropertyInt64.h"
#include "QtnProperty/PropertyUInt64.h"
#include "QtnProperty/Delegates/Core/PropertyDelegateQString.h"

CEGUIManipulator::CEGUIManipulator(QGraphicsItem* parent, CEGUI::Window* widget)
    : ResizableRectItem(parent)
    , _widget(widget)
{
    setFlags(ItemIsFocusable | ItemIsSelectable | ItemIsMovable | ItemSendsGeometryChanges);

    createPropertySet();
}

CEGUIManipulator::~CEGUIManipulator()
{
    delete _propertySet;
}

void CEGUIManipulator::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget)
{
    painter->save();

    if (preventManipulatorOverlap())
    {
        // NOTE: This is just an option because it's very performance intensive, most people editing big layouts will
        //       want this disabled. But it makes editing nicer and fancier :-)

        // We are drawing the outlines after CEGUI has already been rendered so he have to clip overlapping parts
        // we basically query all items colliding with ourselves and if that's a manipulator and is over us we subtract
        // that from the clipped path.
        QPainterPath clipPath;
        clipPath.addRect(QRectF(-scenePos().x(), -scenePos().y(), scene()->sceneRect().width(), scene()->sceneRect().height()));

        // FIXME: I used self.collidingItems() but that seems way way slower than just going over everything on the scene
        //        in reality we need siblings of ancestors recursively up to the top
        //
        //        this just begs for optimisation in the future
        auto collidingItems = scene()->items();
        for (QGraphicsItem* item : collidingItems)
        {
            if (!item->isVisible() || item == this) continue;

            CEGUIManipulator* manipulator = dynamic_cast<CEGUIManipulator*>(item);
            if (!manipulator) continue;

            // Check if the item is above us
            // FIXME: nasty nasty way to do this
            bool isAbove = false;
            for (QGraphicsItem* itm : scene()->items())
            {
                if (itm == this)
                {
                    isAbove = true;
                    break;
                }
                else if (itm == item) break;
            }

            if (isAbove)
            {
                QPainterPath boundingClipPath;
                boundingClipPath.addRect(item->boundingRect());
                clipPath = clipPath.subtracted(boundingClipPath.translated(item->scenePos() - scenePos()));
            }
        }

        // We clip using stencil buffers to prevent overlapping outlines appearing
        // FIXME: This could potentially get very slow for huge layouts
        painter->setClipPath(clipPath);
    }

    impl_paint(painter, option, widget);

    painter->restore();
}

void CEGUIManipulator::impl_paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget)
{
    ResizableRectItem::paint(painter, option, widget);

    if (!_widget) return;

    const bool drawGuides = (isSelected() || _resizeInProgress || isAnyHandleSelected());
    if (!drawGuides) return;

    // Draw guides

    const auto baseSize = getBaseSize();
    const auto widgetPosition = _widget->getPosition();
    const auto widgetSize = _widget->getSize();

    const auto scaleXInPixels = static_cast<qreal>(CEGUI::CoordConverter::asAbsolute(CEGUI::UDim(widgetPosition.d_x.d_scale, 0.f), baseSize.d_width));
    const auto offsetXInPixels = static_cast<qreal>(widgetPosition.d_x.d_offset);

    const auto scaleYInPixels = static_cast<qreal>(CEGUI::CoordConverter::asAbsolute(CEGUI::UDim(widgetPosition.d_y.d_scale, 0.f), baseSize.d_height));
    const auto offsetYInPixels = static_cast<qreal>(widgetPosition.d_y.d_offset);

    const auto scaleWidthInPixels = static_cast<qreal>(CEGUI::CoordConverter::asAbsolute(CEGUI::UDim(widgetSize.d_width.d_scale, 0.f), baseSize.d_width));
    const auto offsetWidthInPixels = static_cast<qreal>(widgetSize.d_width.d_offset);

    const auto scaleHeightInPixels = static_cast<qreal>(CEGUI::CoordConverter::asAbsolute(CEGUI::UDim(widgetSize.d_height.d_scale, 0.f), baseSize.d_height));
    const auto offsetHeightInPixels = static_cast<qreal>(widgetSize.d_height.d_offset);

    QPointF startXPoint(0.0, 0.0);
    QPointF startHPoint(0.0, 0.0);
    qreal hOffsetX = 1.0;
    switch (_widget->getHorizontalAlignment())
    {
        case CEGUI::HorizontalAlignment::Left:
        {
            startXPoint = (rect().topLeft() + rect().bottomLeft()) / 2.0;
            startHPoint = rect().topRight();
            break;
        }
        case CEGUI::HorizontalAlignment::Centre:
        {
            startXPoint = rect().center();
            startHPoint = rect().topRight();
            break;
        }
        case CEGUI::HorizontalAlignment::Right:
        {
            startXPoint = (rect().topRight() + rect().bottomRight()) / 2.0;
            startHPoint = rect().topLeft();
            hOffsetX = -1.0;
            break;
        }
    }

    QPointF startYPoint(0.0, 0.0);
    QPointF startWPoint(0.0, 0.0);
    qreal wOffsetY = 1.0;
    switch (_widget->getVerticalAlignment())
    {
        case CEGUI::VerticalAlignment::Top:
        {
            startYPoint = (rect().topLeft() + rect().topRight()) / 2.0;
            startWPoint = rect().bottomLeft();
            break;
        }
        case CEGUI::VerticalAlignment::Centre:
        {
            startYPoint = rect().center();
            startWPoint = rect().bottomLeft();
            break;
        }
        case CEGUI::VerticalAlignment::Bottom:
        {
            startYPoint = (rect().bottomLeft() + rect().bottomRight()) / 2.0;
            startWPoint = rect().topLeft();
            wOffsetY = -1.0;
            break;
        }
    }

    const auto midXPoint = startXPoint - QPointF(offsetXInPixels, 0.0);
    const auto endXPoint = midXPoint - QPointF(scaleXInPixels, 0.0);
    const auto xOffset = QPointF(0.0, (scaleXInPixels * offsetXInPixels < 0.0) ? 1.0 : 0.0);

    const auto midYPoint = startYPoint - QPointF(0.0, offsetYInPixels);
    const auto endYPoint = midYPoint - QPointF(0.0, scaleYInPixels);
    const auto yOffset = QPointF((scaleYInPixels * offsetYInPixels < 0) ? 1.0 : 0.0, 0.0);

    const auto midWPoint = startWPoint + QPointF(scaleWidthInPixels, 0.0);
    const auto endWPoint = midWPoint + QPointF(offsetWidthInPixels, 0.0);
    const auto wOffset = QPointF(0.0, (scaleWidthInPixels * offsetWidthInPixels < 0.0) ? wOffsetY : 0.0);

    const auto midHPoint = startHPoint + QPointF(0.0, scaleHeightInPixels);
    const auto endHPoint = midHPoint + QPointF(0.0, offsetHeightInPixels);
    const auto hOffset = QPointF((scaleHeightInPixels * offsetHeightInPixels < 0.0) ? hOffsetX : 0.0, 0.0);

    QPen pen(QColor(0, 255, 0, 255), 0); // Width 0 means 1 px size no matter the transformation
    painter->setPen(pen);
    painter->drawLine(startXPoint, midXPoint);
    painter->drawLine(startYPoint, midYPoint);
    painter->drawLine(midWPoint + wOffset, endWPoint + wOffset);
    painter->drawLine(midHPoint + hOffset, endHPoint + hOffset);
    pen.setColor(QColor(255, 0, 0, 255));
    painter->setPen(pen);
    painter->drawLine(startWPoint, midWPoint);
    painter->drawLine(startHPoint, midHPoint);
    painter->drawLine(midXPoint + xOffset, endXPoint + xOffset);
    painter->drawLine(midYPoint + yOffset, endYPoint + yOffset);
}

bool CEGUIManipulator::isLayoutContainer() const
{
    return !!dynamic_cast<CEGUI::LayoutContainer*>(_widget);
}

bool CEGUIManipulator::isInLayoutContainer() const
{
    return dynamic_cast<CEGUI::LayoutContainer*>(_widget->getParent());
}

bool CEGUIManipulator::isInTabControl() const
{
    // TabControl stores its tabs in a content pane auto-widget
    return _widget->getParent() && dynamic_cast<CEGUI::TabControl*>(_widget->getParent()->getParent());
}

QSizeF CEGUIManipulator::getMinSize() const
{
    if (_widget)
    {
        auto size = CEGUI::CoordConverter::asAbsolute(_widget->getMinSize(), _widget->getRootContainerSize(), false);
        return QSizeF(static_cast<qreal>(size.d_width), static_cast<qreal>(size.d_height));
    }

    return QSizeF();
}

QSizeF CEGUIManipulator::getMaxSize() const
{
    if (_widget)
    {
        auto size = CEGUI::CoordConverter::asAbsolute(_widget->getMaxSize(), _widget->getRootContainerSize(), false);
        return QSizeF(static_cast<qreal>(size.d_width), static_cast<qreal>(size.d_height));
    }

    return QSizeF();
}

static void alignSpan(qreal& start, qreal& end, qreal length, bool startMoved, bool endMoved, int alignMode)
{
    if (startMoved && !endMoved)
        start = end - length;
    else if (endMoved && !startMoved)
        end = start + length;
    else if (alignMode == 1)
    {
        const qreal center = (start + end) * 0.5;
        start = center - length * 0.5;
        end = center + length * 0.5;
    }
    else if (alignMode == 2)
        start = end - length;
    else
        end = start + length;
}

QRectF CEGUIManipulator::constrainResizeRect(QRectF rect, QRectF oldRect)
{
    if (!_widget || _widget->getAspectMode() == CEGUI::AspectMode::Ignore || _widget->getAspectRatio() <= 0.f)
        return ResizableRectItem::constrainResizeRect(rect, oldRect);

    const qreal ratio = static_cast<qreal>(_widget->getAspectRatio());
    const auto moved = [](qreal a, qreal b) { return std::abs(a - b) >= static_cast<qreal>(0.0001); };
    const bool leftMoved = moved(rect.left(), oldRect.left());
    const bool rightMoved = moved(rect.right(), oldRect.right());
    const bool topMoved = moved(rect.top(), oldRect.top());
    const bool bottomMoved = moved(rect.bottom(), oldRect.bottom());
    const bool horizMoved = leftMoved || rightMoved;
    const bool vertMoved = topMoved || bottomMoved;
    if (!horizMoved && !vertMoved)
        return oldRect;

    qreal w = std::max<qreal>(0.0, rect.width());
    qreal h = std::max<qreal>(0.0, rect.height());
    if (horizMoved && !vertMoved)
        h = w / ratio;
    else if (vertMoved && !horizMoved)
        w = h * ratio;
    else if (std::abs(w - oldRect.width()) >= std::abs(h - oldRect.height()) * ratio)
        h = w / ratio;
    else
        w = h * ratio;

    const auto minSize = getMinSize();
    const auto maxSize = getMaxSize();
    const qreal minW = std::max(minSize.width(), minSize.height() * ratio);
    const qreal maxW = (maxSize.width() > 0.0 && maxSize.height() > 0.0) ? std::min(maxSize.width(), maxSize.height() * ratio)
                     : (maxSize.width() > 0.0) ? maxSize.width()
                     : (maxSize.height() > 0.0) ? maxSize.height() * ratio
                     : 0.0;
    if (maxW > 0.0)
        w = std::min(w, maxW);
    w = std::max(w, maxW > 0.0 ? std::min(minW, maxW) : minW);
    h = w / ratio;

    const int hAlign = (_widget->getHorizontalAlignment() == CEGUI::HorizontalAlignment::Centre) ? 1
                     : (_widget->getHorizontalAlignment() == CEGUI::HorizontalAlignment::Right) ? 2 : 0;
    const int vAlign = (_widget->getVerticalAlignment() == CEGUI::VerticalAlignment::Centre) ? 1
                     : (_widget->getVerticalAlignment() == CEGUI::VerticalAlignment::Bottom) ? 2 : 0;

    qreal left = oldRect.left(), right = oldRect.right();
    qreal top = oldRect.top(), bottom = oldRect.bottom();
    alignSpan(left, right, w, leftMoved, rightMoved, hAlign);
    alignSpan(top, bottom, h, topMoved, bottomMoved, vAlign);

    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

CEGUI::Sizef CEGUIManipulator::getBaseSize() const
{
    if (_widget && _widget->getParent() && !_widget->isNonClient())
        return _widget->getParent()->getUnclippedInnerRect().get().getSize();
    else
        return _widget->getParentPixelSize();
}

float CEGUIManipulator::getAnchorMinX() const
{
    return _widget->getPosition().d_x.d_scale;
}

float CEGUIManipulator::getAnchorMaxX() const
{
    return getAnchorMinX() + _widget->getSize().d_width.d_scale;
}

float CEGUIManipulator::getAnchorMinY() const
{
    return _widget->getPosition().d_y.d_scale;
}

float CEGUIManipulator::getAnchorMaxY() const
{
    return getAnchorMinY() + _widget->getSize().d_height.d_scale;
}

// Returns an effective parent rect in a scene coord system
QRectF CEGUIManipulator::getParentSceneRect() const
{
    if (!_widget || !scene()) return QRectF();

    if (_widget->getParent())
    {
        const CEGUI::Rectf parentRect = _widget->getParent()->getChildContentArea(_widget->isNonClient()).get();
        return QRectF(static_cast<qreal>(parentRect.left()),
                      static_cast<qreal>(parentRect.top()),
                      static_cast<qreal>(parentRect.getWidth()),
                      static_cast<qreal>(parentRect.getHeight()));
    }
    else
    {
        const CEGUI::Sizef& ctxSize = _widget->getGUIContext().getSurfaceSize();
        return QRectF(0.0, 0.0, static_cast<qreal>(ctxSize.d_width), static_cast<qreal>(ctxSize.d_height));
    }
}

static QRectF getAnchorReferenceSceneRect(const CEGUIManipulator& manipulator)
{
    QRectF referenceRect = manipulator.getParentSceneRect();

    // Layout containers place their children. Base the sizing guides at the child's position.
    if (manipulator.isInLayoutContainer())
    {
        referenceRect.moveTo(manipulator.scenePos());
    }
    else if (const auto* widget = manipulator.getWidget())
    {
        // Subtract the unified position from the widget's top-left to recover its alignment origin.
        const CEGUI::Sizef parentSize(static_cast<float>(referenceRect.width()), static_cast<float>(referenceRect.height()));
        const auto origin = widget->getUnclippedOuterRect().get().getPosition()
            - CEGUI::CoordConverter::asAbsolute(widget->getPosition(), parentSize, false);
        referenceRect.moveTo(static_cast<qreal>(origin.x), static_cast<qreal>(origin.y));
    }

    return referenceRect;
}

// Calculates a rect composed of anchor limits (relative parts of the widget area) in a scene coord system
QRectF CEGUIManipulator::getAnchorsSceneRect() const
{
    const QRectF parentRect = getAnchorReferenceSceneRect(*this);
    const auto& widgetPos = getWidget()->getPosition();
    const auto& widgetSize = getWidget()->getSize();
    return QRectF(parentRect.x() + parentRect.width() * static_cast<qreal>(widgetPos.d_x.d_scale),
                  parentRect.y() + parentRect.height() * static_cast<qreal>(widgetPos.d_y.d_scale),
                  parentRect.width() * static_cast<qreal>(widgetSize.d_width.d_scale),
                  parentRect.height() * static_cast<qreal>(widgetSize.d_height.d_scale));
}

QPointF CEGUIManipulator::scenePixelToAnchor(QPointF scenePixel) const
{
    const QRectF parentRect = getAnchorReferenceSceneRect(*this);

    return QPointF(qFuzzyIsNull(parentRect.width()) ? 0.0 : (scenePixel.x() - parentRect.x()) / parentRect.width(),
                   qFuzzyIsNull(parentRect.height()) ? 0.0 : (scenePixel.y() - parentRect.y()) / parentRect.height());
}

void CEGUIManipulator::setAnchors(float minX, float maxX, float minY, float maxY, bool preserveEffectiveSize)
{
    const CEGUI::Sizef baseSize = getBaseSize();

    CEGUI::UVector2 deltaPos;
    CEGUI::USize deltaSize;

    // Min X
    {
        const float deltaMinX = minX - getAnchorMinX();
        if (preserveEffectiveSize)
        {
            float pixelDelta = deltaMinX * baseSize.d_width;
            if (useIntegersForAbsoluteResize())
                pixelDelta = std::round(pixelDelta);
            deltaPos.d_x.d_offset -= pixelDelta;
            deltaSize.d_width.d_offset += pixelDelta;
        }
        deltaPos.d_x.d_scale += deltaMinX;
        deltaSize.d_width.d_scale -= deltaMinX;
    }

    // Min Y
    {
        const float deltaMinY = minY - getAnchorMinY();
        if (preserveEffectiveSize)
        {
            float pixelDelta = deltaMinY * baseSize.d_height;
            if (useIntegersForAbsoluteResize())
                pixelDelta = std::round(pixelDelta);
            deltaPos.d_y.d_offset -= pixelDelta;
            deltaSize.d_height.d_offset += pixelDelta;
        }
        deltaPos.d_y.d_scale += deltaMinY;
        deltaSize.d_height.d_scale -= deltaMinY;
    }

    // Max X
    {
        const float deltaMaxX = maxX - getAnchorMaxX();
        if (preserveEffectiveSize)
        {
            float pixelDelta = deltaMaxX * baseSize.d_width;
            if (useIntegersForAbsoluteResize())
                pixelDelta = std::round(pixelDelta);
            deltaSize.d_width.d_offset -= pixelDelta;
        }
        deltaSize.d_width.d_scale += deltaMaxX;
    }

    // Max Y
    {
        const float deltaMaxY = maxY - getAnchorMaxY();
        if (preserveEffectiveSize)
        {
            float pixelDelta = deltaMaxY * baseSize.d_height;
            if (useIntegersForAbsoluteResize())
                pixelDelta = std::round(pixelDelta);
            deltaSize.d_height.d_offset -= pixelDelta;
        }
        deltaSize.d_height.d_scale += deltaMaxY;
    }

    adjustPositionDeltaOnResize(deltaPos, deltaSize);

    CEGUI::UVector2 newPos = _widget->getPosition() + deltaPos;
    CEGUI::USize newSize = _widget->getSize() + deltaSize;

    // Assigns exact scales for default alignments so float cancellation cannot drift anchors like 1.0
    if (_widget->getHorizontalAlignment() == CEGUI::HorizontalAlignment::Left)
    {
        newPos.d_x.d_scale = minX;
        newSize.d_width.d_scale = maxX - minX;
    }
    if (_widget->getVerticalAlignment() == CEGUI::VerticalAlignment::Top)
    {
        newPos.d_y.d_scale = minY;
        newSize.d_height.d_scale = maxY - minY;
    }

    CEGUIUtils::setWidgetArea(_widget, newPos, newSize);

    updateFromWidget();
    updatePropertiesFromWidget({"Size", "Position", "Area"});
}

void CEGUIManipulator::notifyHandleSelected(ResizingHandle* handle)
{
    ResizableRectItem::notifyHandleSelected(handle);
    moveToFront();
}

void CEGUIManipulator::notifyResizeStarted()
{
    ResizableRectItem::notifyResizeStarted();

    _resizeStarted = true;
    _prevPos = _widget->getPosition();
    _prevSize = _widget->getSize();
    _resizeStartPixelSize = _widget->getPixelSize();

    for (QGraphicsItem* childItem : childItems())
        hideWhileDragging(childItem);

    // Hide siblings in the same layout container
    if (isInLayoutContainer())
        for (auto item : parentItem()->childItems())
            if (item != this) hideWhileDragging(item);
}

static inline void roundPointFloor(QPointF& point)
{
    point.setX(std::floor(point.x()));
    point.setY(std::floor(point.y()));
}

static inline void roundSizeFloor(QSizeF& size)
{
    size.setWidth(std::floor(size.width()));
    size.setHeight(std::floor(size.height()));
}

void CEGUIManipulator::notifyResizeProgress(QPointF newPos, QSizeF newSize)
{
    assert(_resizeStarted);

    ResizableRectItem::notifyResizeProgress(newPos, newSize);

    // Absolute pixel deltas
    auto pixelDeltaPos = newPos - _resizeStartPos;
    auto pixelDeltaSize = newSize - _resizeStartRect.size();

    const bool useAbsolute = useAbsoluteCoordsForResize();
    if (useAbsolute && useIntegersForAbsoluteResize())
    {
        roundPointFloor(pixelDeltaPos);
        roundSizeFloor(pixelDeltaSize);
    }

    const auto baseSize = getBaseSize();
    const auto pixelsToUSize = [useAbsolute, baseSize](float w, float h)
    {
        if (useAbsolute)
            return CEGUI::USize(CEGUI::UDim(0.f, w), CEGUI::UDim(0.f, h));
        return CEGUI::USize(
            CEGUI::UDim(qFuzzyIsNull(baseSize.d_width) ? 0.f : w / baseSize.d_width, 0.f),
            CEGUI::UDim(qFuzzyIsNull(baseSize.d_height) ? 0.f : h / baseSize.d_height, 0.f));
    };

    const auto deltaSize = pixelsToUSize(static_cast<float>(pixelDeltaSize.width()), static_cast<float>(pixelDeltaSize.height()));
    const auto posAsSize = pixelsToUSize(static_cast<float>(pixelDeltaPos.x()), static_cast<float>(pixelDeltaPos.y()));
    const CEGUI::UVector2 deltaPos(posAsSize.d_width, posAsSize.d_height);

    CEGUI::UVector2 adjustedDeltaPos = deltaPos;
    adjustPositionDeltaOnResize(adjustedDeltaPos, deltaSize);
    CEGUIUtils::setWidgetArea(_widget, _prevPos + adjustedDeltaPos, _prevSize + deltaSize);

    // Re-compensate alignment if CEGUI's actual pixelSize delta differs (e.g. AspectMode or MinSize/MaxSize clamping).
    if (_widget->getHorizontalAlignment() != CEGUI::HorizontalAlignment::Left ||
        _widget->getVerticalAlignment() != CEGUI::VerticalAlignment::Top)
    {
        const CEGUI::Sizef actualDelta = _widget->getPixelSize() - _resizeStartPixelSize;
        if (std::abs(actualDelta.d_width - static_cast<float>(pixelDeltaSize.width())) > 0.01f ||
            std::abs(actualDelta.d_height - static_cast<float>(pixelDeltaSize.height())) > 0.01f)
        {
            adjustedDeltaPos = deltaPos;
            adjustPositionDeltaOnResize(adjustedDeltaPos, pixelsToUSize(actualDelta.d_width, actualDelta.d_height));
            CEGUIUtils::setWidgetArea(_widget, _prevPos + adjustedDeltaPos, _prevSize + deltaSize);
        }
    }

    updatePropertiesFromWidget({"Size", "Position", "Area"});
}

void CEGUIManipulator::notifyResizeFinished(QPointF newPos, QSizeF newSize)
{
    ResizableRectItem::notifyResizeFinished(newPos, newSize);

    updateFromWidget();

    for (QGraphicsItem* childItem : childItems())
    {
        CEGUIManipulator* child = dynamic_cast<CEGUIManipulator*>(childItem);
        if (child)
        {
            child->setVisible(true);
            child->updateFromWidget();
        }
    }

    // Show siblings in the same layout container
    if (isInLayoutContainer())
        for (auto item : parentItem()->childItems())
            if (item != this && dynamic_cast<CEGUIManipulator*>(item))
                item->setVisible(true);

    if (parentItem())
        static_cast<CEGUIManipulator*>(parentItem())->updateFromWidget(true);
}

void CEGUIManipulator::notifyMoveStarted()
{
    ResizableRectItem::notifyMoveStarted();

    _moveStarted = true;
    _prevPos = _widget->getPosition();

    for (QGraphicsItem* childItem : childItems())
        hideWhileDragging(childItem);
}

// Hiding the grabbed item would stop dragging when several widgets are selected
void CEGUIManipulator::hideWhileDragging(QGraphicsItem* item) const
{
    const QGraphicsItem* grabber = scene() ? scene()->mouseGrabberItem() : nullptr;
    if (dynamic_cast<CEGUIManipulator*>(item) && item != grabber && !(grabber && item->isAncestorOf(grabber)))
        item->setVisible(false);
}

void CEGUIManipulator::notifyMoveProgress(QPointF newPos)
{
    assert(_moveStarted);

    ResizableRectItem::notifyMoveProgress(newPos);

    // Absolute pixel deltas
    // NB: sometimes we move pos (self), sometimes rect (child handles), so we must take both into account
    auto pixelDeltaPos = newPos - _moveStartPos;

    CEGUI::UVector2 deltaPos;
    if (useAbsoluteCoordsForMove())
    {
        if (useIntegersForAbsoluteMove()) roundPointFloor(pixelDeltaPos);

        deltaPos = CEGUI::UVector2(
                    CEGUI::UDim(0.f, static_cast<float>(pixelDeltaPos.x())),
                    CEGUI::UDim(0.f, static_cast<float>(pixelDeltaPos.y())));
    }
    else
    {
        auto baseSize = getBaseSize();
        deltaPos = CEGUI::UVector2(
                    CEGUI::UDim(qFuzzyIsNull(baseSize.d_width) ? 0.f : static_cast<float>(pixelDeltaPos.x()) / baseSize.d_width, 0.f),
                    CEGUI::UDim(qFuzzyIsNull(baseSize.d_height) ? 0.f : static_cast<float>(pixelDeltaPos.y()) / baseSize.d_height, 0.f));
    }

    _widget->setPosition(_prevPos + deltaPos);

    updatePropertiesFromWidget({"Position", "Area"});
}

void CEGUIManipulator::notifyMoveFinished(QPointF newPos)
{
    ResizableRectItem::notifyMoveFinished(newPos);

    updateFromWidget();

    for (QGraphicsItem* childItem : childItems())
    {
        CEGUIManipulator* child = dynamic_cast<CEGUIManipulator*>(childItem);
        if (child)
        {
            child->setVisible(true);
            child->updateFromWidget();
        }
    }
}

// Updates this manipulator with associated widget properties. Mainly position and size.
// callUpdate - if True we also call update on the widget itself before
//              querying its properties
// updateParentLCs - if True we update ancestor layout containers
void CEGUIManipulator::updateFromWidget(bool callUpdate, bool updateAncestorLCs)
{
    assert(_widget);
    if (!_widget) return;

    if (updateAncestorLCs)
    {
        // We are trying to find a topmost LC (in case of nested LCs) and recursively update it
        QGraphicsItem* topmostLC = nullptr;
        auto item = parentItem();
        while (item && static_cast<CEGUIManipulator*>(item)->isLayoutContainer())
        {
            topmostLC = item;
            item = item->parentItem();
        }

        if (topmostLC)
        {
            static_cast<CEGUIManipulator*>(topmostLC)->updateFromWidget(true, false);

            // No need to continue, this method will get called again with updateAncestorLCs = false
            return;
        }
    }

    if (callUpdate) _widget->update(0.f);

    // Just in case widget or widget name changed. Also updates a tooltip.
    onWidgetNameChanged();

    const auto unclippedOuterRect = _widget->getUnclippedOuterRect().get();
    auto pos = unclippedOuterRect.getPosition();
    auto size = unclippedOuterRect.getSize();

    // Translate position to the parent manipulator space. Note that this may not be a direct parent widget!
    // Also note that we use parent outer rect, not a content area, because outer rects are used for manipulators.
    if (parentItem())
        if (auto parentWidget = static_cast<CEGUIManipulator*>(parentItem())->getWidget())
            pos -= parentWidget->getUnclippedOuterRect().get().getPosition();

    _ignoreGeometryChanges = true;
    setPos(QPointF(static_cast<qreal>(pos.x), static_cast<qreal>(pos.y)));
    setRect(QRectF(0.0, 0.0, static_cast<qreal>(size.d_width), static_cast<qreal>(size.d_height)));
    _ignoreGeometryChanges = false;

    // If we are updating top to bottom we don't need to update ancestor
    // layout containers, they will already be updated
    for (auto item : childItems())
        if (auto manip = dynamic_cast<CEGUIManipulator*>(item))
            manip->updateFromWidget(callUpdate, false);
}

// Detaches itself from the GUI hierarchy and the manipulator hierarchy.
// detachWidget - should we detach the CEGUI widget as well?
// destroyWidget - should we destroy the CEGUI widget after it's detached?
// recursive - recurse into children?
// This method doesn't destroy this instance immediately but it will be destroyed automatically
// when nothing is referencing it.
void CEGUIManipulator::detach(bool detachWidget, bool destroyWidget, bool recursive)
{
    // Don't detach or destroy auto windows and their hierarchies
    detachWidget = (detachWidget && !_widget->isAutoWindow());

    // Descend if recursive
    if (recursive)
    {
        for (QGraphicsItem* childItem : childItems())
        {
            CEGUIManipulator* child = dynamic_cast<CEGUIManipulator*>(childItem);
            if (child)
            {
                child->detach(detachWidget, destroyWidget, true);
                delete child;
            }
        }
    }

    // Detach from the GUI hierarchy
    if (detachWidget) CEGUIUtils::removeChild(_widget);

    // Detach from the parent manipulator
    scene()->removeItem(this);

    if (detachWidget && destroyWidget)
    {
        CEGUI::WindowManager::getSingleton().destroyWindow(_widget);
        _widget = nullptr;
        updateTooltip();
    }
}

QString CEGUIManipulator::getWidgetName() const
{
    return _widget ? CEGUIUtils::stringToQString(_widget->getName()) : "<Unknown>";
}

QString CEGUIManipulator::getWidgetType() const
{
    return _widget ? CEGUIUtils::stringToQString(_widget->getType()) : "<Unknown>";
}

QString CEGUIManipulator::getWidgetFactoryType() const
{
    return _widget ? CEGUIUtils::stringToQString(_widget->getFactoryType()) : "<Unknown>";
}

QString CEGUIManipulator::getWidgetPath(bool excludeAutoWidgets) const
{
    if (!_widget) return "<Unknown>";

    if (!excludeAutoWidgets) return CEGUIUtils::stringToQString(_widget->getNamePath());

    // Terminal widget is always present even if it is an auto-widget
    QString name = CEGUIUtils::stringToQString(_widget->getName());
    auto w = _widget->getParent();
    while (w)
    {
        if (!w->isAutoWindow())
            name = CEGUIUtils::stringToQString(w->getName()) + "/" + name;
        w = w->getParent();
    }

    return name;
}

size_t CEGUIManipulator::getWidgetChildCount() const
{
    if (!_widget) return 0;
    if (auto tabControl = dynamic_cast<CEGUI::TabControl*>(_widget))
        return tabControl->getTabCount();
    if (auto scrollablePane = dynamic_cast<CEGUI::ScrollablePane*>(_widget))
        return scrollablePane->getContentPane()->getChildCount();
    return _widget->getChildCount();
}

size_t CEGUIManipulator::getWidgetIndexInParent() const
{
    return (_widget && _widget->getParent()) ? _widget->getParent()->getChildIndex(_widget) : 0;
}

// Creates a child manipulator suitable for a child widget of manipulated widget
// This is there to allow overriding (if user subclasses the Manipulator, child manipulators are likely to be also subclassed)
CEGUIManipulator* CEGUIManipulator::createChildManipulator(CEGUI::Window* childWidget)
{
    return new CEGUIManipulator(this, childWidget);
}

void CEGUIManipulator::getChildManipulators(std::vector<CEGUIManipulator*>& outList, bool recursive)
{
    for (QGraphicsItem* item : childItems())
    {
        CEGUIManipulator* manipulator = dynamic_cast<CEGUIManipulator*>(item);
        if (manipulator)
        {
            outList.push_back(manipulator);
            if (recursive) manipulator->getChildManipulators(outList, true);
        }
    }
}

// Retrieves a manipulator relative to this manipulator by given widget path
CEGUIManipulator* CEGUIManipulator::getManipulatorByPath(QStringView widgetPath) const
{
    if (widgetPath.isEmpty()) return const_cast<CEGUIManipulator*>(this);
    auto sepPos = widgetPath.indexOf('/');
    QStringView baseName = (sepPos < 0) ? widgetPath : widgetPath.left(sepPos);
    QStringView remainder = (sepPos < 0) ? QStringView() : widgetPath.mid(sepPos + 1);

    // Some widgets store their children in auto container, but CEED treats them as
    // immediate children. Autocontainer therefore is skipped here.
    const QString autoContainerName =
            dynamic_cast<CEGUI::TabControl*>(_widget) ? CEGUIUtils::stringToQString(CEGUI::TabControl::ContentPaneName) :
            dynamic_cast<CEGUI::ScrollablePane*>(_widget) ? CEGUIUtils::stringToQString(CEGUI::ScrollablePane::ScrolledContainerName) :
            "";
    if (baseName == autoContainerName)
    {
        if (remainder.isEmpty()) return const_cast<CEGUIManipulator*>(this);
        sepPos = remainder.indexOf('/');
        baseName = (sepPos < 0) ? remainder : remainder.left(sepPos);
        remainder = (sepPos < 0) ? QStringView() : remainder.mid(sepPos + 1);
    }

    for (QGraphicsItem* item : childItems())
    {
        if (auto manipulator = dynamic_cast<CEGUIManipulator*>(item))
            if (manipulator->getWidgetName() == baseName)
                return manipulator->getManipulatorByPath(remainder);
    }

    return nullptr;
}

// TODO: to CEGUIUtils? Pass widget instead of manipulator?
void CEGUIManipulator::forEachChildWidget(std::function<void (CEGUI::Window*)> callback) const
{
    if (auto tabControl = dynamic_cast<CEGUI::TabControl*>(_widget))
    {
        const size_t count = tabControl->getTabCount();
        for (size_t i = 0; i < count; ++i)
            callback(tabControl->getTabContentsAtIndex(i));
    }
    else if (auto scrollablePane = dynamic_cast<CEGUI::ScrollablePane*>(_widget))
    {
        const size_t count = scrollablePane->getContentPane()->getChildCount();
        for (size_t i = 0; i < count; ++i)
            callback(scrollablePane->getContentPane()->getChildAtIndex(i));
    }
    else
    {
        const size_t count = _widget->getChildCount();
        for (size_t i = 0; i < count; ++i)
            callback(_widget->getChildAtIndex(i));
    }
}

// Goes through child widgets of the manipulated widget and creates manipulator for each one.
// recursive - recurse into children?
// skipAutoWidgets - if true, auto widgets will be skipped over
// checkExisting - hint to skip search, useful for initial construction
void CEGUIManipulator::createChildManipulators(bool recursive, bool skipAutoWidgets, bool checkExisting)
{
    forEachChildWidget([this, skipAutoWidgets, recursive, checkExisting](CEGUI::Window* childWidget)
    {
        if (checkExisting && getManipulatorByPath(CEGUIUtils::stringToQString(childWidget->getName())))
            return;

        if (childWidget->isAutoWindow())
        {
            // Grid LC creates dummy placeholder auto-widgets. We don't want manipulators for them.
            if (skipAutoWidgets || dynamic_cast<CEGUI::GridLayoutContainer*>(_widget))
                return;
        }

        auto childManipulator = createChildManipulator(childWidget);
        childManipulator->updateFromWidget();
        if (recursive)
            childManipulator->createChildManipulators(true, skipAutoWidgets, checkExisting);
    });
}

void CEGUIManipulator::moveToFront()
{
    _widget->moveToFront();

    if (!parentItem()) return;

    for (auto&& item : parentItem()->childItems())
        if (item != this)
            item->stackBefore(this);

    static_cast<CEGUIManipulator*>(parentItem())->moveToFront();
}

static void updatePropertyFromWidget(CEGUI::Window& widget, const CEGUI::Property& ceguiProp, QtnProperty& prop)
{
    // FIXME: Qtn doesn't allow to update immutable property even if it is changed in object.
    // For now we hack this by temporarily enable writing.
    if (!ceguiProp.isWritable())
        prop.removeState(QtnPropertyStateImmutable);

    prop.fromStr(CEGUIUtils::stringToQString(ceguiProp.get(&widget)));

    // FIXME: see above
    if (!ceguiProp.isWritable())
        prop.addState(QtnPropertyStateImmutable);
}

// Notify the property manager that the values of the given properties have changed for this widget
void CEGUIManipulator::updatePropertiesFromWidget(const QStringList& propertyNames)
{
    for (const QString& propertyName : propertyNames)
    {
        auto it = _propertyMap.find(propertyName);
        if (it != _propertyMap.end())
        {
            updatePropertyFromWidget(*_widget, *it->second.first, *it->second.second);

            if (propertyName == "Name") onWidgetNameChanged();
        }
    }
}

void CEGUIManipulator::updateAllPropertiesFromWidget()
{
    for (const auto& pair : _propertyMap)
        updatePropertyFromWidget(*_widget, *pair.second.first, *pair.second.second);

    onWidgetNameChanged();
}

static QStringList& rememberedPropertyStates(const QString& settingsKey)
{
    static QHash<QString, QStringList> states;
    auto it = states.find(settingsKey);
    if (it == states.end())
        it = states.insert(settingsKey, qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->value(settingsKey).toStringList());
    return it.value();
}

static void applyRememberedCollapseState(QtnPropertyBase* prop, const QString& key, const QString& settingsKey, bool rememberWhenExpanded)
{
    if (rememberedPropertyStates(settingsKey).contains(key) != rememberWhenExpanded)
        prop->addState(QtnPropertyStateCollapsed);

    QObject::connect(prop, &QtnPropertyBase::propertyDidChange, prop, [prop, key, settingsKey, rememberWhenExpanded](QtnPropertyChangeReason reason)
    {
        if (!(reason & QtnPropertyChangeReasonStateLocal) || PropertyPanel::isApplyingFilter()) return;

        auto& states = rememberedPropertyStates(settingsKey);
        bool changed = false;
        if (prop->isCollapsed() != rememberWhenExpanded)
        {
            if (!states.contains(key))
            {
                states.append(key);
                changed = true;
            }
        }
        else
            changed = states.removeOne(key);

        if (changed)
            qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->setValue(settingsKey, states);
    });
}

void CEGUIManipulator::createPropertySet()
{
    _propertyMap.clear();
    if (_propertySet) delete _propertySet;

    if (!_widget)
    {
        _propertySet = nullptr;
        return;
    }

    _propertySet = new QtnPropertySet(nullptr);

    std::map<QString, QtnPropertySet*> subsets;
    auto it = _widget->getPropertyIterator();
    while (!it.isAtEnd())
    {
        CEGUI::Property* ceguiProp = it.getCurrentValue();

        if (!ceguiProp->isReadable())
        {
            ++it;
            continue;
        }

        // Categorize properties by CEGUI property origin
        QtnPropertySet* parentSet = _propertySet;
        QString propName = CEGUIUtils::stringToQString(ceguiProp->getName());
        QString category = CEGUIUtils::stringToQString(ceguiProp->getOrigin());
        if (category.startsWith("CEGUI/")) category = category.mid(6);
        if (!category.isEmpty())
        {
            auto it = subsets.find(category);
            if (it == subsets.end())
            {
                // Insertion into _propertySet delayed for sorting, see below
                parentSet = new QtnPropertySet(QtnPropertySet::SortOrder::Ascend);
                parentSet->setParent(_propertySet);
                parentSet->setName(category);
                applyRememberedCollapseState(parentSet, category, "propertyView/collapsedCategories", false);
                subsets.emplace(std::move(category), parentSet);
            }
            else parentSet = it->second;
        }

        QtnProperty* prop = nullptr;
        const auto& propertyDataType = ceguiProp->getDataType(); // could be overridden through a property map
        if (propertyDataType == "bool")
            prop = new QtnPropertyBool(parentSet);
        else if (propertyDataType == "std::uint32_t")
        {
            auto typedProp = new QtnPropertyUInt(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<std::uint32_t>().fromString(ceguiProp->getDefault(_widget)));
            prop = typedProp;
        }
        else if (propertyDataType == "std::uint64_t")
        {
            auto typedProp = new QtnPropertyUInt64(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<std::uint64_t>().fromString(ceguiProp->getDefault(_widget)));
            prop = typedProp;
        }
        else if (propertyDataType == "int16")
        {
            auto typedProp = new QtnPropertyInt(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<std::int16_t>().fromString(ceguiProp->getDefault(_widget)));
            typedProp->setMinValue(std::numeric_limits<uint16_t>().min());
            typedProp->setMaxValue(std::numeric_limits<uint16_t>().max());
            prop = typedProp;
        }
        else if (propertyDataType == "int32")
        {
            auto typedProp = new QtnPropertyInt(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<std::int32_t>().fromString(ceguiProp->getDefault(_widget)));
            prop = typedProp;
        }
        else if (propertyDataType == "int64")
        {
            auto typedProp = new QtnPropertyInt64(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<std::int64_t>().fromString(ceguiProp->getDefault(_widget)));
            prop = typedProp;
        }
        else if (propertyDataType == "float")
        {
            auto typedProp = new QtnPropertyFloat(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<float>().fromString(ceguiProp->getDefault(_widget)));
            prop = typedProp;
        }
        else if (propertyDataType == "double")
        {
            auto typedProp = new QtnPropertyDouble(parentSet);
            typedProp->setDefaultValue(CEGUI::PropertyHelper<double>().fromString(ceguiProp->getDefault(_widget)));
            prop = typedProp;
        }
        else if (propertyDataType == "HorizontalAlignment")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumHorizontalAlignment());
            prop = enumProp;
        }
        else if (propertyDataType == "VerticalAlignment")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumVerticalAlignment());
            prop = enumProp;
        }
        else if (propertyDataType == "AspectMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumAspectMode());
            prop = enumProp;
        }
        else if (propertyDataType == "DefaultParagraphDirection")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumDefaultParagraphDirection());
            prop = enumProp;
        }
        else if (propertyDataType == "WindowUpdateMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumWindowUpdateMode());
            prop = enumProp;
        }
        else if (propertyDataType == "VerticalFormatting")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumVerticalFormatting());
            prop = enumProp;
        }
        else if (propertyDataType == "HorizontalFormatting")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumHorizontalFormatting());
            prop = enumProp;
        }
        else if (propertyDataType == "VerticalTextFormatting")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumVerticalTextFormatting());
            prop = enumProp;
        }
        else if (propertyDataType == "HorizontalTextFormatting")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumHorizontalTextFormatting());
            prop = enumProp;
        }
        else if (propertyDataType == "SortMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumItemListBaseSortMode());
            prop = enumProp;
        }
        else if (propertyDataType == "ViewSortMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumViewSortMode());
            prop = enumProp;
        }
        else if (propertyDataType == "ScrollbarDisplayMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumScrollbarDisplayMode());
            prop = enumProp;
        }
        else if (propertyDataType == "TextInputMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumTextInputMode());
            prop = enumProp;
        }
        else if (propertyDataType == "SelectionMode")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumSelectionMode());
            prop = enumProp;
        }
        else if (propertyDataType == "SortDirection")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumSortDirection());
            prop = enumProp;
        }
        else if (propertyDataType == "MenubarDirection")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumMenubarDirection());
            prop = enumProp;
        }
        else if (propertyDataType == "TabPanePosition")
        {
            auto enumProp = new QtnPropertyEnum(parentSet);
            enumProp->setEnumInfo(&CEGUIManager::Instance().enumTabPanePosition());
            prop = enumProp;
        }
        else if (propertyDataType == "Font")
        {
            prop = new QtnPropertyQString(parentSet);
            prop->setDelegateInfo({"Callback"});

            //???FIXME: Qtn - can use central string list without per-property copying?
            QtnGetCandidatesFn getCb = []() { return CEGUIManager::Instance().getAvailableFonts(); };
            prop->setDelegateAttribute("GetCandidatesFn", QVariant::fromValue(getCb));

            // TODO: font creation dialogue (https://github.com/cegui/ceed-cpp/issues/62)
            QtnCreateCandidateFn createCb = [](QWidget* /*parent*/, QString /*candidate*/) { return QString{}; };
            prop->setDelegateAttribute("CreateCandidateFn", QVariant::fromValue(createCb));
        }
        else if (propertyDataType == "Image")
        {
            prop = new QtnPropertyQString(parentSet);
            prop->setDelegateInfo({"Callback"});

            //???FIXME: Qtn - can use central string list without per-property copying?
            QtnGetCandidatesFn getCb = []() { return CEGUIManager::Instance().getAvailableImages(); };
            prop->setDelegateAttribute("GetCandidatesFn", QVariant::fromValue(getCb));

            QtnCreateCandidateFn createCb = [](QWidget* /*parent*/, QString /*candidate*/) { return QString{}; };
            prop->setDelegateAttribute("CreateCandidateFn", QVariant::fromValue(createCb));
        }
        else if (propertyDataType == "UVector2")
            prop = new QtnPropertyUVector2(parentSet);
        else if (propertyDataType == "UVector3")
            prop = new QtnPropertyUVector3(parentSet);
        else if (propertyDataType == "USize")
            prop = new QtnPropertyUSize(parentSet);
        else if (propertyDataType == "URect")
            prop = new QtnPropertyURect(parentSet);
        else if (propertyDataType == "UBox")
            prop = new QtnPropertyUBox(parentSet);
        else if (propertyDataType == "UDim")
            prop = new QtnPropertyUDim(parentSet);
        else if (propertyDataType == "Colour")
            prop = new QtnPropertyColour(parentSet);
        else if (propertyDataType == "ColourRect")
            prop = new QtnPropertyColourRect(parentSet);
        else if (propertyDataType == "vec2")
            prop = new QtnPropertyGlmVec2(parentSet);
        else if (propertyDataType == "quat")
            prop = new QtnProperty2DRotation(parentSet); // TODO: improve with full-fledged quaternion?
        else if (propertyDataType == "Sizef")
            prop = new QtnPropertySizef(parentSet);
        else if (propertyDataType == "Rectf")
            prop = new QtnPropertyRectf(parentSet);
        else if (propertyDataType == "NumOfTextLinesToShow")
        {
            // TODO: improve
            // float with special value with meaning "auto"
            prop = new QtnPropertyFloat(parentSet);
        }
        else // "String" and any other
        {
            prop = new QtnPropertyQString(parentSet);

            if (propertyDataType != "String")
            {
                const QString type = CEGUIUtils::stringToQString(propertyDataType);
                QMessageBox::warning(nullptr, "Unknown property type",
                                     QString("Property type '%1' is unknown, string inspector will be used").arg(type));
            }
            else
            {
                // TODO: some properties may want multiline support, add them to the condition
                const bool multiline = false;
                prop->setDelegateAttribute(qtnMultiLineEditAttr(), multiline);
            }
        }

        prop->setName(propName);
        prop->setDescription(CEGUIUtils::stringToQString(ceguiProp->getHelp()));
        prop->fromStr(CEGUIUtils::stringToQString(ceguiProp->get(_widget)));
        applyRememberedCollapseState(prop, parentSet->name() + '/' + propName, "propertyView/expandedProperties", true);
        if (!ceguiProp->isWritable())
            prop->addState(QtnPropertyStateImmutable);

        parentSet->addChildProperty(prop, true);

        QObject::connect(prop, &QtnProperty::propertyDidChange, [this, prop, ceguiProp](QtnPropertyChangeReason reason)
        {
            if (reason & QtnPropertyChangeReasonEdit)
                onPropertyChanged(prop, ceguiProp);
        });

        _propertyMap.emplace(prop->name(), std::pair<CEGUI::Property*, QtnProperty*>{ ceguiProp, prop });

        ++it;
    }

    // We want to see some categories at the beginning of the list
    const QStringList fixedOrderFirst = { "Element", "Window" };
    for (const QString& name : fixedOrderFirst)
    {
        auto itSet = subsets.find(name);
        if (itSet != subsets.end())
        {
            _propertySet->addChildProperty(itSet->second, true);
            subsets.erase(itSet);
        }
    }

    // Unknown is always the last
    QtnPropertySet* unknownSet = nullptr;
    auto itSet = subsets.find("Unknown");
    if (itSet != subsets.end())
    {
        unknownSet = itSet->second;
        subsets.erase(itSet);
    }

    for (const auto& pair : subsets)
        _propertySet->addChildProperty(pair.second, true);

    if (unknownSet) _propertySet->addChildProperty(unknownSet, true);
}

void CEGUIManipulator::adjustPositionDeltaOnResize(CEGUI::UVector2& deltaPos, const CEGUI::USize& deltaSize)
{
    // Because the Qt manipulator is always top left aligned in the CEGUI sense,
    // we have to process the size to factor in alignments if they differ
    switch (_widget->getHorizontalAlignment())
    {
        case CEGUI::HorizontalAlignment::Centre:
            deltaPos.d_x += CEGUI::UDim(0.5f, 0.5f) * deltaSize.d_width; break;
        case CEGUI::HorizontalAlignment::Right:
            deltaPos.d_x += deltaSize.d_width; break;
        default: break;
    }
    switch (_widget->getVerticalAlignment())
    {
        case CEGUI::VerticalAlignment::Centre:
            deltaPos.d_y += CEGUI::UDim(0.5f, 0.5f) * deltaSize.d_height; break;
        case CEGUI::VerticalAlignment::Bottom:
            deltaPos.d_y += deltaSize.d_height; break;
        default: break;
    }
}

void CEGUIManipulator::onWidgetNameChanged()
{
    updateTooltip();
    updatePropertiesFromWidget({"NamePath"});
}

void CEGUIManipulator::updateTooltip()
{
    if (_widget)
    {
        auto pxSize = _widget->calculatePixelSize();
        setToolTip(QString(getWidgetName() + " (" + getWidgetType() + ")<br><i>%1 x %2 px</i>")
                   .arg(static_cast<qlonglong>(pxSize.d_width))
                   .arg(static_cast<qlonglong>(pxSize.d_height)));
    }
    else setToolTip("");
}

void CEGUIManipulator::onPropertyChanged(const QtnPropertyBase* property, CEGUI::Property* ceguiProperty)
{
    QString value;
    if (property->toStr(value))
    {
        ceguiProperty->set(_widget, CEGUIUtils::qStringToString(value));
        updateFromWidget(false, true);
        update();
    }
}

bool CEGUIManipulator::shouldBeSkipped() const
{
    if (!_widget->isAutoWindow()) return false;
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();
    const bool hideDeadEndAutoWidgets = settings->getEntryValue("layout/visual/hide_deadend_autowidgets").toBool();
    return hideDeadEndAutoWidgets && !hasNonAutoWidgetDescendants();
}

static bool impl_hasNonAutoWidgetDescendants(CEGUI::Window* widget)
{
    if (!widget->isAutoWindow()) return true;

    const size_t count = widget->getChildCount();
    for (size_t i = 0; i < count; ++i)
        if (impl_hasNonAutoWidgetDescendants(widget->getChildAtIndex(i)))
            return true;

    return false;
}

// Checks whether there are non-auto widgets nested in this widget.
// Self is a descendant of self in this context!
bool CEGUIManipulator::hasNonAutoWidgetDescendants() const
{
    return impl_hasNonAutoWidgetDescendants(_widget);
}

bool CEGUIManipulator::canAcceptChildren(size_t count, bool showErrorMessages) const
{
    if (!count) return true;

    // Grid layout accepts fixed number of children
    auto glc = dynamic_cast<CEGUI::GridLayoutContainer*>(_widget);
    if (glc && !glc->isAutoGrowing())
    {
        const size_t capacity = glc->getGridWidth() * glc->getGridHeight();
        if (!capacity)
        {
            if (showErrorMessages)
                QMessageBox::warning(nullptr, "Can't accept a child", "Grid layout container must have non-zero dimensions to accept children");
            return false;
        }
        else
        {
            auto childCount = glc->getActualChildCount();
            if (capacity < childCount + count)
            {
                if (showErrorMessages)
                    QMessageBox::warning(nullptr, "Can't accept a child",
                                         QString("You must increase grid dimensions to insert %1 children.\n"
                                                 "There are %2 free cells.").arg(count).arg(capacity - childCount));
                return false;
            }
        }
    }

    return true;
}

QVariant CEGUIManipulator::itemChange(QGraphicsItem::GraphicsItemChange change, const QVariant& value)
{
    if (change == ItemSelectedHasChanged)
    {
        if (value.toBool()) moveToFront();
    }

    return ResizableRectItem::itemChange(change, value);
}
