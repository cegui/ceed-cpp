#include "src/ui/imageset/ImagesetEntry.h"
#include "src/ui/imageset/ImageEntry.h"
#include "src/editors/imageset/ImagesetVisualMode.h"
#include "src/util/Utils.h"
#include "src/Application.h"
#include "qfilesystemwatcher.h"
#include "qmessagebox.h"
#include "qcursor.h"
#include "qfileinfo.h"
#include "qdir.h"
#include "qdom.h"
#include "qpen.h"
#include <qxmlstream.h>

ImagesetEntry::ImagesetEntry(ImagesetVisualMode& visualMode)
    : QObject(&visualMode)
    , QGraphicsPixmapItem() // Top-level item
    , _visualMode(visualMode)
{
    setShapeMode(BoundingRectShape);
    setCursor(Qt::ArrowCursor);

    transparencyBackground = new QGraphicsRectItem(this);
    transparencyBackground->setFlags(ItemStacksBehindParent);
    transparencyBackground->setBrush(Utils::getCheckerboardBrush());
    transparencyBackground->setPen(QPen(QColor(Qt::transparent)));
    connect(qobject_cast<Application*>(qApp), &Application::themeChanged, this, [this]()
    {
        transparencyBackground->setBrush(Utils::getCheckerboardBrush());
    });
}

ImagesetEntry::~ImagesetEntry()
{
    delete imageMonitor;
}

void ImagesetEntry::loadFromElement(const QDomElement& xml)
{
    _name = xml.attribute("name", "Unknown");

    const QString imageRelPath = xml.attribute("imagefile", "");
    const QString imageAbsPath = imageRelPath.isEmpty() ?
                "" :
                QFileInfo(_visualMode.getEditor().getFilePath()).dir().absoluteFilePath(imageRelPath);
    loadImage(imageAbsPath);

    nativeHorzRes = xml.attribute("nativeHorzRes", "800").toInt();
    nativeVertRes = xml.attribute("nativeVertRes", "600").toInt();

    autoScaled = xml.attribute("autoScaled", "false");

    auto xmlImage = xml.firstChildElement("Image");
    while (!xmlImage.isNull())
    {
        ImageEntry* image = new ImageEntry(this);
        image->loadFromElement(xmlImage);
        imageEntries.push_back(image);

        xmlImage = xmlImage.nextSiblingElement("Image");
    }
}

void ImagesetEntry::saveToXml(QXmlStreamWriter& xml)
{
    xml.writeStartElement("Imageset");
    xml.writeAttribute("version", "2");
    xml.writeAttribute("name", _name);
    xml.writeAttribute("imagefile", QDir::cleanPath(QFileInfo(_visualMode.getEditor().getFilePath()).dir().relativeFilePath(_imageAbsPath)));
    xml.writeAttribute("nativeHorzRes", QString::number(nativeHorzRes));
    xml.writeAttribute("nativeVertRes", QString::number(nativeVertRes));
    xml.writeAttribute("autoScaled", autoScaled);

    for (const auto& image : imageEntries)
        image->saveToXml(xml);

    xml.writeEndElement();
}

ImageEntry* ImagesetEntry::createImageEntry(int index)
{
    ImageEntry* image = new ImageEntry(this);
    if (index >= 0 && index < static_cast<int>(imageEntries.size()))
    {
        // Keep the drawing order equal to the order in the file
        image->stackBefore(imageEntries[index]);
        imageEntries.insert(imageEntries.begin() + index, image);
    }
    else
        imageEntries.push_back(image);
    return image;
}

ImageEntry* ImagesetEntry::getImageEntry(const QString& name) const
{
    auto it = std::find_if(imageEntries.begin(), imageEntries.end(), [&name](ImageEntry* ent)
    {
        return ent->name() == name;
    });

    //assert(it != imageEntries.end());
    return (it != imageEntries.end()) ? (*it) : nullptr;
}

// Limits the image position to the texture bounds and rounds to pixels
QPointF ImagesetEntry::constrainImagePos(QPointF pos, QSizeF size) const
{
    if (!pixmap().isNull())
    {
        const auto bounds = boundingRect();
        const qreal maxX = std::max(bounds.left(), bounds.right() - size.width());
        const qreal maxY = std::max(bounds.top(), bounds.bottom() - size.height());
        pos.setX(std::min(maxX, std::max(pos.x(), bounds.left())));
        pos.setY(std::min(maxY, std::max(pos.y(), bounds.top())));
    }

    return QPointF(round(pos.x()), round(pos.y()));
}

void ImagesetEntry::removeImageEntry(const QString& name)
{
    auto it = std::find_if(imageEntries.begin(), imageEntries.end(), [&name](ImageEntry* ent)
    {
        return ent->name() == name;
    });

    if (it == imageEntries.end()) return;

    ImageEntry* image = (*it);

    imageEntries.erase(it);

    image->setParentItem(nullptr);
    _visualMode.scene()->removeItem(image);

    delete image;
}

// Monitor the image with a QFilesystemWatcher, ask user to reload if changes to the file were made
void ImagesetEntry::onImageChangedByExternalProgram()
{
    //???really here? or maybe somewhere in MainWindow?
    //can subscribe on global file watcher, MainWindow will process dialog,
    //and if user chooses to reload file, signal will be emitted or method will be called.

    if (displayingReloadAlert) return;

    displayingReloadAlert = true;

    auto ret = QMessageBox::question(qobject_cast<Application*>(qApp)->getMainWindow(),
                                     QString("Underlying image '%1' has been modified externally!").arg(_imageAbsPath),
                                     "The file has been modified outside the CEGUI Unified Editor.\n\nReload the file?\n\n"
                                     "If you select Yes, UNDO HISTORY MIGHT BE PARTIALLY BROKEN UNLESS THE NEW SIZE IS THE "
                                     "SAME OR LARGER THAN THE OLD!",
                                     QMessageBox::No | QMessageBox::Yes,
                                     QMessageBox::No); // defaulting to No is safer IMO

    if (ret == QMessageBox::Yes) loadImage(_imageAbsPath);

    displayingReloadAlert = false;
}

// Replaces the underlying image (if any is loaded) to the image on given relative path
// Relative path is relative to the directory where the .imageset file resides
// (which is usually your project's imageset resource group path)
void ImagesetEntry::loadImage(const QString& absPath)
{
    // If imageMonitor is null, then no images are being watched or the
    // editor is first being opened up
    // Otherwise, the image is being changed or switched, and the monitor
    // should update itself accordingly
    if (imageMonitor && !_imageAbsPath.isEmpty())
        imageMonitor->removePath(_imageAbsPath);

    _imageAbsPath = absPath;

    setPixmap(_imageAbsPath.isEmpty() ? QPixmap() : QPixmap(absPath));
    transparencyBackground->setRect(boundingRect());

    // Go over all image entries and set their position to force them to be constrained
    // to the new pixmap's dimensions
    for (auto& imageEntry : imageEntries)
    {
        imageEntry->setPos(imageEntry->pos());
        imageEntry->updateDockWidget();
    }

    _visualMode.refreshSceneRect();

    if (!imageMonitor)
    {
        imageMonitor = new QFileSystemWatcher();
        connect(imageMonitor, &QFileSystemWatcher::fileChanged, this, &ImagesetEntry::onImageChangedByExternalProgram);
    }
    if (!_imageAbsPath.isEmpty())
        imageMonitor->addPath(absPath);
}
