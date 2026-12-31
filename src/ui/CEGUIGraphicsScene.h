#ifndef CEGUIGRAPHICSSCENE_H
#define CEGUIGRAPHICSSCENE_H

#include "qgraphicsscene.h"
#include <CEGUI/Event.h>
#include <glm/glm.hpp>

// A scene that draws CEGUI as it's background. Subclass this to be able to show Qt graphic
// items and widgets on top of the embedded CEGUI widget! Interaction is also supported.

namespace CEGUI
{
    class GUIContext;
    class Image;
}

class QOpenGLFramebufferObject;

class CEGUIGraphicsScene : public QGraphicsScene
{
public:

    CEGUIGraphicsScene(QObject* parent = nullptr, float width = 0.f, float height = 0.f);
    virtual ~CEGUIGraphicsScene() override;

    virtual void setCEGUIDisplaySize(float width, float height);
    void injectCEGUITime();
    bool isCEGUIRedrawNeeded() const;
    void drawCEGUIContextOffscreen();
    QImage getCEGUIScreenshot();

    CEGUI::GUIContext* getCEGUIContext() const { return ceguiContext; }
    float getContextWidth() const { return contextWidth; }
    float getContextHeight() const { return contextHeight; }
    QList<QGraphicsItem*> topLevelItems() const;

    QOpenGLFramebufferObject* getOffscreenBuffer() const { return _fbo; }

    bool ensureDefaultFontExists();

protected:

    virtual void mousePressEvent(QGraphicsSceneMouseEvent* event) override;

    void drawCEGUIContextInternal();
    bool onCEGUIElementTransformed(const CEGUI::EventArgs& args);
    void syncCEGUIDisplaySize();
    void reportRenderingError(const QString& message, QString& lastError);

    CEGUI::GUIContext* ceguiContext = nullptr;
    QOpenGLFramebufferObject* _fbo = nullptr;

    qint64 _timeOfLastPulse;

    CEGUI::Event::ScopedConnection _elementMovedConnection;
    CEGUI::Event::ScopedConnection _elementRotatedConnection;

    // CEGUI cursor state from the last drawn frame for dirty checks
    const CEGUI::Image* _drawnCursorImage = nullptr;
    glm::vec2 _drawnCursorPosition = glm::vec2(0.f, 0.f);

    qreal padding = 30.0;
    float contextWidth = 0.f;
    float contextHeight = 0.f;
    QString _lastTimePulseError;
    QString _lastRenderingError;
};

#endif // CEGUIGRAPHICSSCENE_H
