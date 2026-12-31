#include "src/util/ThemedIconEngine.h"
#include <qguiapplication.h>
#include <qhash.h>
#include <qpainter.h>
#include <qpalette.h>
#include <qpixmapcache.h>
#include <qplugin.h>
#include <algorithm>

Q_IMPORT_PLUGIN(ThemedIconPlugin)

QIconEngine* ThemedIconPlugin::create(const QString& fileName)
{
    auto engine = new ThemedIconEngine();
    if (!fileName.isEmpty()) engine->addFile(fileName, QSize(), QIcon::Normal, QIcon::Off);
    return engine;
}

void ThemedIconEngine::addFile(const QString& fileName, const QSize& /*size*/, QIcon::Mode /*mode*/, QIcon::State /*state*/)
{
    // Keep the first loaded image because it is scaled down as needed
    if (!_image.isNull()) return;

    // Share decoded source images across icons so tree views and delegates do not decode PNGs repeatedly
    static QHash<QString, QImage> decodedImages;
    auto it = decodedImages.constFind(fileName);
    if (it == decodedImages.constEnd())
    {
        QImage loaded;
        if (!loaded.load(fileName)) return;
        loaded.convertTo(QImage::Format_ARGB32);
        it = decodedImages.insert(fileName, loaded);
    }

    _image = it.value();
    _fileName = fileName;
    _themed = fileName.startsWith(":/icons/") && fileName != ":/icons/ceed.png";
}

QPixmap ThemedIconEngine::pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state)
{
    const QSize scaledSize = actualSize(size, mode, state);
    if (scaledSize.isEmpty()) return QPixmap();

    const auto group = (mode == QIcon::Disabled) ? QPalette::Disabled : QPalette::Active;
    const auto role = (mode == QIcon::Selected) ? QPalette::HighlightedText : QPalette::WindowText;
    const QColor colour = QGuiApplication::palette().color(group, role);

    const QString cacheKey = QString("ceed_icon:%1:%2x%3:%4:%5").arg(_fileName).arg(scaledSize.width()).arg(scaledSize.height())
            .arg(static_cast<int>(mode)).arg(colour.rgba());
    QPixmap result;
    if (QPixmapCache::find(cacheKey, &result)) return result;

    QImage image = _image.scaled(scaledSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y)
    {
        auto line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            const QRgb pixel = line[x];
            const int brightest = std::max({ qRed(pixel), qGreen(pixel), qBlue(pixel) });
            int alpha = qAlpha(pixel);
            if (mode == QIcon::Disabled) alpha = alpha * 2 / 5;

            if (_themed)
            {
                // The accent colour fades into black where both touch, so blend by brightness
                const int accent = (mode == QIcon::Selected) ? 0 : std::min(255, brightest * 255 / 234);
                const auto blend = [accent](int accentPart, int themePart) { return std::min(255, accentPart + themePart * (255 - accent) / 255); };
                line[x] = qRgba(blend(accent ? qRed(pixel) : 0, colour.red()), blend(accent ? qGreen(pixel) : 0, colour.green()),
                                blend(accent ? qBlue(pixel) : 0, colour.blue()), alpha);
            }
            else
                line[x] = qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), alpha);
        }
    }

    result = QPixmap::fromImage(image);
    QPixmapCache::insert(cacheKey, result);
    return result;
}

void ThemedIconEngine::paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state)
{
    const qreal ratio = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
    QPixmap image = pixmap((QSizeF(rect.size()) * ratio).toSize(), mode, state);
    image.setDevicePixelRatio(ratio);

    QRectF target(QPointF(), image.deviceIndependentSize());
    target.moveCenter(QRectF(rect).center());
    painter->drawPixmap(target.topLeft(), image);
}

QSize ThemedIconEngine::actualSize(const QSize& size, QIcon::Mode /*mode*/, QIcon::State /*state*/)
{
    const QSize scaled = _image.size().scaled(size, Qt::KeepAspectRatio);
    return (scaled.width() > _image.width()) ? _image.size() : scaled;
}

QList<QSize> ThemedIconEngine::availableSizes(QIcon::Mode /*mode*/, QIcon::State /*state*/)
{
    return _image.isNull() ? QList<QSize>() : QList<QSize>{ _image.size() };
}
