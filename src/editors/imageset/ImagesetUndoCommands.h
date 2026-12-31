#ifndef IMAGESETUNDOCOMMANDS_H
#define IMAGESETUNDOCOMMANDS_H

#include "qundostack.h"
#include "qvariant.h"
#include "qrect.h"

constexpr int ImagesetUndoCommandBase = 1100;

// Undo commands in this file intentionally use Qt's primitives because
// it's easier to work with and avoids unnecessary conversions all the time

class ImagesetVisualMode;
class ImageEntry;

// All values of an image that are needed to recreate it
struct ImagesetImageRecord
{
    ImagesetImageRecord() = default;
    explicit ImagesetImageRecord(ImageEntry& image);

    void createImage(ImagesetVisualMode& visualMode) const;

    QString name;
    QPointF pos;
    QSizeF size;
    QPoint offset;
    QPoint nativeRes;
    QString autoScaled;
    int index = -1; // Position in the imageset, -1 is the end
};

// This command simply moves given images from old position to the new.
// You can use GeometryChangeCommand instead and use the same rects as old new as current rects,
// this is there just to save memory.
class ImagesetMoveCommand : public QUndoCommand
{
public:

    struct Record
    {
        QString name;
        QPointF oldPos;
        QPointF newPos;
    };

    ImagesetMoveCommand(ImagesetVisualMode& visualMode, std::vector<Record>&& imageRecords);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 1; }
    virtual bool mergeWith(const QUndoCommand* other) override;
    void refreshText();

protected:

    qreal biggestDelta = 0.0;

    ImagesetVisualMode& _visualMode;
    std::vector<Record> _imageRecords;
};

// Changes geometry of given images, that means that positions as well as rects might change.
// Can even implement MoveCommand as a special case but would eat more RAM.
class ImagesetGeometryChangeCommand : public QUndoCommand
{
public:

    struct Record
    {
        QString name;
        QPointF oldPos;
        QRectF oldRect;
        QPointF newPos;
        QRectF newRect;
    };

    ImagesetGeometryChangeCommand(ImagesetVisualMode& visualMode, std::vector<Record>&& imageRecords);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 2; }
    virtual bool mergeWith(const QUndoCommand* other) override;
    void refreshText();

protected:

    qreal biggestMoveDelta = 0.0;
    qreal biggestResizeDelta = 0.0;

    ImagesetVisualMode& _visualMode;
    std::vector<Record> _imageRecords;
};

// TODO: create base class for ImagesetMoveCommand and ImagesetOffsetMoveCommand, very similar code
class ImagesetOffsetMoveCommand : public QUndoCommand
{
public:

    struct Record
    {
        QString name;
        QPointF oldPos;
        QPointF newPos;
    };

    ImagesetOffsetMoveCommand(ImagesetVisualMode& visualMode, std::vector<Record>&& imageRecords);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 3; }
    virtual bool mergeWith(const QUndoCommand* other) override;
    void refreshText();

protected:

    qreal biggestDelta = 0.0;

    ImagesetVisualMode& _visualMode;
    std::vector<Record> _imageRecords;
};

// Changes name of one image (always just one image!)
class ImageRenameCommand : public QUndoCommand
{
public:

    ImageRenameCommand(ImagesetVisualMode& visualMode, const QString& oldName, const QString& newName);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 4; }
    virtual bool mergeWith(const QUndoCommand* other) override;

protected:

    ImagesetVisualMode& _visualMode;
    QString _oldName;
    QString _newName;
};

// Changes one property of the image. We do this separately from Move, OffsetMove, etc commands because
// we want to always merge in this case.
class ImagePropertyEditCommand : public QUndoCommand
{
public:

    ImagePropertyEditCommand(ImagesetVisualMode& visualMode, const QString& imageName, const QString& propertyName, const QVariant& oldValue, const QVariant& newValue);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 5; }
    virtual bool mergeWith(const QUndoCommand* other) override;

protected:

    ImagesetVisualMode& _visualMode;
    QString _imageName;
    QString _propertyName;
    QVariant _oldValue;
    QVariant _newValue;
};

// Creates one image with given parameters
class ImagesetCreateCommand : public QUndoCommand
{
public:

    ImagesetCreateCommand(ImagesetVisualMode& visualMode, const QString& name, QPointF pos, QSizeF size, QPoint offset);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 6; }

protected:

    ImagesetVisualMode& _visualMode;
    QString _name;
    QPointF _pos;
    QSizeF _size;
    QPoint _offset;
};

// Deletes given image entries
class ImagesetDeleteCommand : public QUndoCommand
{
public:

    using Record = ImagesetImageRecord;

    ImagesetDeleteCommand(ImagesetVisualMode& visualMode, std::vector<Record>&& imageRecords);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 7; }

protected:

    ImagesetVisualMode& _visualMode;
    std::vector<Record> _imageRecords;
};

// Changes name of the imageset
class ImagesetRenameCommand : public QUndoCommand
{
public:

    ImagesetRenameCommand(ImagesetVisualMode& visualMode, const QString& oldName, const QString& newName);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 8; }
    virtual bool mergeWith(const QUndoCommand* other) override;

protected:

    ImagesetVisualMode& _visualMode;
    QString _oldName;
    QString _newName;
};

// Changes the underlying image of the imageset
class ImagesetChangeImageCommand : public QUndoCommand
{
public:

    ImagesetChangeImageCommand(ImagesetVisualMode& visualMode, const QString& oldName, const QString& newName);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 9; }
    virtual bool mergeWith(const QUndoCommand* other) override;

protected:

    ImagesetVisualMode& _visualMode;
    QString _oldName;
    QString _newName;
};

// Changes native resolution of the imageset
class ImagesetChangeNativeResolutionCommand : public QUndoCommand
{
public:

    ImagesetChangeNativeResolutionCommand(ImagesetVisualMode& visualMode, QPoint oldResolution, QPoint newResolution);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 10; }
    virtual bool mergeWith(const QUndoCommand* other) override;

protected:

    ImagesetVisualMode& _visualMode;
    QPoint _oldResolution;
    QPoint _newResolution;
};

// Changes auto scaled value of the imageset
class ImagesetChangeAutoScaledCommand : public QUndoCommand
{
public:

    ImagesetChangeAutoScaledCommand(ImagesetVisualMode& visualMode, const QString& oldAutoScaled, const QString& newAutoScaled);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 11; }
    virtual bool mergeWith(const QUndoCommand* other) override;

protected:

    ImagesetVisualMode& _visualMode;
    QString _oldAutoScaled;
    QString _newAutoScaled;
};

// Duplicates given image entries
class ImagesetDuplicateCommand : public QUndoCommand
{
public:

    using Record = ImagesetImageRecord;

    ImagesetDuplicateCommand(ImagesetVisualMode& visualMode, std::vector<Record>&& imageRecords);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 12; }

protected:

    ImagesetVisualMode& _visualMode;
    std::vector<Record> _imageRecords;
};

// This command pastes clipboard data to the given imageset. Based on ImagesetDuplicateCommand.
// TODO: combine with ImagesetDuplicateCommand? Lots of similar code.
class ImagesetPasteCommand : public QUndoCommand
{
public:

    using Record = ImagesetImageRecord;

    ImagesetPasteCommand(ImagesetVisualMode& visualMode, std::vector<Record>&& imageRecords);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override { return ImagesetUndoCommandBase + 13; }

protected:

    ImagesetVisualMode& _visualMode;
    std::vector<Record> _imageRecords;
};

#endif // IMAGESETUNDOCOMMANDS_H
