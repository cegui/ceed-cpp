#ifndef THEMEDICONENGINE_H
#define THEMEDICONENGINE_H

#include <qiconengine.h>
#include <qiconengineplugin.h>
#include <qimage.h>

// Draws the icons from data/icons in the text colour of the current theme. Coloured parts keep their colour.
class ThemedIconEngine : public QIconEngine
{
public:

    virtual void addFile(const QString& fileName, const QSize& size, QIcon::Mode mode, QIcon::State state) override;
    virtual void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override;
    virtual QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override;
    virtual QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override;
    virtual QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override;
    virtual bool isNull() override { return _image.isNull(); }
    virtual QString key() const override { return "ThemedIconEngine"; }
    virtual QIconEngine* clone() const override { return new ThemedIconEngine(*this); }

protected:

    QString _fileName;
    QImage _image;
    bool _themed = false;
};

// Makes QIcon use the engine for every PNG file
class ThemedIconPlugin : public QIconEnginePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QIconEngineFactoryInterface" FILE "ThemedIconEngine.json")

public:

    virtual QIconEngine* create(const QString& fileName) override;
};

#endif // THEMEDICONENGINE_H
