#ifndef IMAGEENTRY_H
#define IMAGEENTRY_H

#include "src/ui/ResizableRectItem.h"
#include <optional>

// Represents the image of the imageset, can be drag moved, selected, resized, ...

class QDomElement;
class QXmlStreamWriter;
class QListWidgetItem;
class ImageLabel;
class ImageOffsetMark;

class ImageEntry : public ResizableRectItem
{
public:

    ImageEntry(QGraphicsItem* parent = nullptr);
    virtual ~ImageEntry() override;

    virtual QRectF constrainResizeRect(QRectF rect, QRectF oldRect) override;
    virtual void notifyResizeStarted() override;
    virtual void notifyResizeFinished(QPointF newPos, QSizeF newSize) override;
    virtual void onScaleChanged(qreal scaleX, qreal scaleY) override;

    // Sets position and rect without clamping to the texture bounds
    void setGeometry(QPointF newPos, QRectF newRect);

    void loadFromElement(const QDomElement& xml);
    void saveToXml(QXmlStreamWriter& xml) const;

    void updateDockWidget();
    void updateListItem();
    void setListItem(QListWidgetItem* newItem) { listItem = newItem; }
    QListWidgetItem* getListItem() const { return listItem; }
    ImageOffsetMark* getOffsetMark() const { return offset; }
    void showLabel(bool show);

    QString name() const;
    void setName(const QString& newName);
    int offsetX() const;
    void setOffsetX(int value);
    int offsetY() const;
    void setOffsetY(int value);
    QString getAutoScaled() const { return autoScaled; }
    int getNativeHorzRes() const { return nativeHorzRes; }
    int getNativeVertRes() const { return nativeVertRes; }
    void setProperty(const QString& name, const QVariant& value);
    QVariant getProperty(const QString& name);
    std::optional<QPointF> getOldPos() const { return oldPosition; }
    bool isHovered() const { return _isHovered; }
    bool isResized() const { return resized; }

    virtual void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    virtual void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;

    void onPotentialMove(bool move);

protected:

    virtual void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget = nullptr) override;
    virtual QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;

    QPixmap getPixmap();
    void updateListItemSelection();

    ImageLabel* label = nullptr;
    ImageOffsetMark* offset = nullptr;
    QListWidgetItem* listItem = nullptr; // This allows fast updates of the list item without looking it up

    QString autoScaled = "";
    int nativeHorzRes = 0;
    int nativeVertRes = 0;
    bool _isHovered = false;
    bool _exactGeometry = false;

    // Used for undo
    bool potentialMove = false;
    std::optional<QPointF> oldPosition;
    bool resized = false;

    QRect _cachedPreviewRect;
    qint64 _cachedPreviewKey = 0;
};

Q_DECLARE_METATYPE(ImageEntry*); // For storing in list items of the ImagesetEditorDockWidget

#endif // IMAGEENTRY_H
