#include "src/ui/CEGUIGraphicsView.h"
#include "src/ui/CEGUIGraphicsScene.h"
#include "src/util/Settings.h"
#include "src/util/SettingsEntry.h"
#include "src/util/Utils.h"
#include "src/cegui/CEGUIUtils.h"
#include "src/Application.h"
#include <CEGUI/System.h>
#include <CEGUI/WindowManager.h>
#include <CEGUI/GUIContext.h>
#include <qopenglwidget.h>
#include <qpaintengine.h>
#include <qopenglframebufferobject.h>
#include <qopengltextureblitter.h>
#include <qopenglcontext.h>
#include <qopenglfunctions.h>
#include <qevent.h>
#include <qlabel.h>

CEGUIGraphicsView::CEGUIGraphicsView(QWidget *parent) :
    ResizableGraphicsView(parent)
{
    // FIXME QTBUG: Qt 5.13.0 text rendering in OpenGL breaks on QOpenGLWidget delete
    setViewport(qobject_cast<Application*>(qApp)->getMainWindow()->allocateOpenGLWidget());
    if (helpLabel) viewport()->stackUnder(helpLabel);

    //setViewport(new QOpenGLWidget());
    setViewportUpdateMode(FullViewportUpdate);

    setOptimizationFlags(DontAdjustForAntialiasing);

    // Prepare to receive input
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    setDragMode(RubberBandDrag);

    blitter = new QOpenGLTextureBlitter();

    _frameTimer.setSingleShot(true);
    _frameTimer.setTimerType(Qt::PreciseTimer);
    _frameTimer.setInterval(1000 / 60);
    connect(&_frameTimer, &QTimer::timeout, this, &CEGUIGraphicsView::onFrameTimer);

    updateCheckerboardBrush();

    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();
    connect(settings->getEntry("cegui/background/checker_width"), &SettingsEntry::valueChanged, this, &CEGUIGraphicsView::updateCheckerboardBrush);
    connect(settings->getEntry("cegui/background/checker_height"), &SettingsEntry::valueChanged, this, &CEGUIGraphicsView::updateCheckerboardBrush);
    connect(settings->getEntry("cegui/background/first_colour"), &SettingsEntry::valueChanged, this, &CEGUIGraphicsView::updateCheckerboardBrush);
    connect(settings->getEntry("cegui/background/second_colour"), &SettingsEntry::valueChanged, this, &CEGUIGraphicsView::updateCheckerboardBrush);
    connect(qobject_cast<Application*>(qApp), &Application::themeChanged, this, &CEGUIGraphicsView::updateCheckerboardBrush);
}

CEGUIGraphicsView::~CEGUIGraphicsView()
{
    auto vp = static_cast<QOpenGLWidget*>(viewport());
    vp->makeCurrent();
    delete blitter;
    vp->doneCurrent();

    // FIXME QTBUG: Qt 5.13.0 text rendering in OpenGL breaks on QOpenGLWidget delete
    qobject_cast<Application*>(qApp)->getMainWindow()->freeOpenGLWidget(viewport());
}

// FIXME: works only for the current scene because we can't catch scene change event
// (Or maybe we can but I have no internet right now to check it)
void CEGUIGraphicsView::injectInput(bool inject)
{
    assert(scene());
    _injectInput = inject;
}

// We override this and draw CEGUI instead of the whole background.
// This method uses a FBO to implement zooming, scrolling around, etc...
// FBOs are therefore required by CEED and it won't run without a GPU that supports them.
void CEGUIGraphicsView::drawBackground(QPainter* painter, const QRectF&)
{
    auto painterType = painter->paintEngine()->type();
    if (painterType != QPaintEngine::OpenGL && painterType != QPaintEngine::OpenGL2)
    {
        qWarning("CEGUIGraphicsView::drawBackground() > needs a QOpenGLWidget viewport on the graphics view");
        return;
    }

    auto ceguiScene = static_cast<CEGUIGraphicsScene*>(scene());
    if (!ceguiScene) return;

    // Start before drawing so the drawing time is part of the interval
    if (continuousRendering) _frameTimer.start();

    const int contextWidth = static_cast<int>(ceguiScene->getContextWidth());
    const int contextHeight = static_cast<int>(ceguiScene->getContextHeight());
    QRect viewportRect(0, 0, contextWidth, contextHeight);
    // Not rounded (so that CEGUI stays aligned with the selection outlines when zoomed)
    const QRectF target = painter->deviceTransform().mapRect(QRectF(viewportRect));
    painter->setPen(Qt::transparent);
    painter->setBrush(checkerboardBrush);
    painter->drawRect(viewportRect);

    // Store view's OpenGL context
    QOpenGLContext* currContext = QOpenGLContext::currentContext();
    QSurface* currSurface = currContext->surface();
    currContext->doneCurrent();

    // The main part of CEGUI rendering. Note that it is rendered in an OpenGL context
    // where its resources are created, since some of them aren't shareable (like VAOs).
    // Resulting texture is shared instead and is blitted to screen in view's context.
    ceguiScene->drawCEGUIContextOffscreen();

    // Restore view's OpenGL context
    currContext->makeCurrent(currSurface);

    painter->beginNativePainting();

    // Restore parameters possibly affected by CEGUI renderer and prepare to blitting
    auto gl = currContext->functions();
    gl->glEnable(GL_BLEND);
    gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const qreal dpr = viewport()->devicePixelRatioF();
    const QRect deviceViewport(0, 0, qRound(viewport()->width() * dpr), qRound(viewport()->height() * dpr));
    gl->glViewport(0, 0, deviceViewport.width(), deviceViewport.height());

    if (QOpenGLFramebufferObject* fbo = ceguiScene->getOffscreenBuffer())
    {
        if (!blitter->isCreated()) blitter->create();
        blitter->bind();
        const QMatrix4x4 targetTransform = QOpenGLTextureBlitter::targetTransform(target, deviceViewport);
        blitter->blit(fbo->texture(), targetTransform, QOpenGLTextureBlitter::OriginBottomLeft);
        blitter->release();
    }

    painter->endNativePainting();

    CEGUI::WindowManager::getSingleton().cleanDeadPool();
}

// Drawing starts the timer again. A hidden view is not drawn, so its timer stops until it is shown.
void CEGUIGraphicsView::onFrameTimer()
{
    auto ceguiScene = static_cast<CEGUIGraphicsScene*>(scene());
    if (!continuousRendering || !ceguiScene || !viewport()->isVisible()) return;

    ceguiScene->injectCEGUITime();

    // Updating the whole scene would also queue item updates that Qt can leave pending for a hidden tab
    if (ceguiScene->isCEGUIRedrawNeeded())
        viewport()->update();
    else
        _frameTimer.start();
}

void CEGUIGraphicsView::updateCheckerboardBrush()
{
    auto&& settings = qobject_cast<Application*>(qApp)->getSettings();
    const auto checkerWidth = settings->getEntryValue("cegui/background/checker_width").toInt();
    const auto checkerHeight = settings->getEntryValue("cegui/background/checker_height").toInt();
    auto* app = qobject_cast<Application*>(qApp);
    auto checkerFirstColour = settings->getEntryValue("cegui/background/first_colour").value<QColor>();
    auto checkerSecondColour = settings->getEntryValue("cegui/background/second_colour").value<QColor>();
    if (app && app->isDarkTheme() &&
        checkerFirstColour == QColor(Qt::darkGray) && checkerSecondColour == QColor(Qt::lightGray))
    {
        checkerFirstColour = QColor(62, 62, 62);
        checkerSecondColour = QColor(78, 78, 78);
    }

    checkerboardBrush = Utils::getCheckerboardBrush(checkerWidth, checkerHeight, checkerFirstColour, checkerSecondColour);

    viewport()->update();
}

void CEGUIGraphicsView::wheelEvent(QWheelEvent* event)
{
    bool handled = false;

    if (_injectInput)
    {
        auto ctx = static_cast<CEGUIGraphicsScene*>(scene())->getCEGUIContext();
        handled = ctx->injectMouseWheelChange(static_cast<float>(event->angleDelta().y()) / 120.f);
    }

    if (!handled) ResizableGraphicsView::wheelEvent(event);
}

void CEGUIGraphicsView::mouseMoveEvent(QMouseEvent* event)
{
    bool handled = false;

    QPointF point = mapToScene(event->pos());
    emit cursorPositionChanged(static_cast<float>(point.x()), static_cast<float>(point.y()));

    if (_injectInput)
    {
        auto ctx = static_cast<CEGUIGraphicsScene*>(scene())->getCEGUIContext();
        ctx->setCursorVisible(true);
        handled = ctx->injectMousePosition(static_cast<float>(point.x()), static_cast<float>(point.y()));
    }

    if (!handled) ResizableGraphicsView::mouseMoveEvent(event);
}

// FIXME: Somehow, if you drag on the Live preview in layout editing on Linux, it drag moves the whole window
void CEGUIGraphicsView::mousePressEvent(QMouseEvent* event)
{
    // Process CEGUI input
    if (_injectInput)
    {
        auto ctx = static_cast<CEGUIGraphicsScene*>(scene())->getCEGUIContext();
        auto button = CEGUIUtils::qtMouseButtonToMouseButton(event->button());
        if (ctx->injectMouseButtonDown(button)) return;
    }

    // Process middle button drag-scrolling
    if (event->button() == Qt::MiddleButton)
    {
        setDragMode(ScrollHandDrag);
        setInteractive(false);
    }

    ResizableGraphicsView::mousePressEvent(event);
}

void CEGUIGraphicsView::mouseReleaseEvent(QMouseEvent* event)
{
    // Process CEGUI input
    if (_injectInput)
    {
        auto ctx = static_cast<CEGUIGraphicsScene*>(scene())->getCEGUIContext();
        auto button = CEGUIUtils::qtMouseButtonToMouseButton(event->button());
        if (ctx->injectMouseButtonUp(button)) return;
    }

    // Process middle button drag-scrolling
    if (event->button() == Qt::MiddleButton)
    {
        setInteractive(true);
        setDragMode(RubberBandDrag);
    }

    ResizableGraphicsView::mouseReleaseEvent(event);
}

void CEGUIGraphicsView::keyPressEvent(QKeyEvent* event)
{
    // Process CEGUI input
    if (_injectInput)
    {
        auto ctx = static_cast<CEGUIGraphicsScene*>(scene())->getCEGUIContext();
        bool handled = false;

        auto key = CEGUIUtils::qtKeyToKey(event->key(), event->modifiers() & Qt::KeypadModifier);
        if (key != CEGUI::Key::Scan::Unknown)
            handled = ctx->injectKeyDown(key);

        auto text = event->text();
        if (!text.isEmpty())
            handled |= ctx->injectChar(text[0].unicode());

        if (handled) return;
    }

    ResizableGraphicsView::keyPressEvent(event);
}

void CEGUIGraphicsView::keyReleaseEvent(QKeyEvent* event)
{
    // Process CEGUI input
    if (_injectInput)
    {
        auto ctx = static_cast<CEGUIGraphicsScene*>(scene())->getCEGUIContext();
        auto key = CEGUIUtils::qtKeyToKey(event->key(), event->modifiers() & Qt::KeypadModifier);
        if (key != CEGUI::Key::Scan::Unknown && ctx->injectKeyUp(key)) return;
    }

    ResizableGraphicsView::keyReleaseEvent(event);
}
