#include "src/ui/CEGUIGraphicsScene.h"
#include "src/cegui/CEGUIManager.h"
#include "src/cegui/CEGUIProject.h"
#include "src/Application.h"
#include <CEGUI/RendererModules/OpenGL/RendererBase.h>
#include <CEGUI/RendererModules/OpenGL/ViewportTarget.h>
#include <CEGUI/System.h>
#include <CEGUI/Renderer.h>
#include <CEGUI/GUIContext.h>
#include <CEGUI/GlobalEventSet.h>
#include <CEGUI/Window.h>
#include <CEGUI/FontManager.h>
#include <CEGUI/Logger.h>
#include "src/cegui/CEGUIUtils.h"
#include "src/ui/MainWindow.h"
#include <qdatetime.h>
#include <qcoreapplication.h>
#include <qevent.h>
#include <qgraphicsitem.h>
#include <qgraphicssceneevent.h>
#include <qopenglcontext.h>
#include <qopenglfunctions.h>
#include <qopenglframebufferobject.h>
#include <qmessagebox.h>
#include <qdir.h>

static void validateResolution(float& width, float& height)
{
    if (width < 1.f || height < 1.f)
    {
        auto project = CEGUIManager::Instance().getCurrentProject();
        if (project)
        {
            width = project->getDefaultResolution().width();
            height = project->getDefaultResolution().height();
        }
        else
        {
            width = 1280.f;
            height = 720.f;
        }
    }
}

CEGUIGraphicsScene::CEGUIGraphicsScene(QObject* parent, float width, float height)
    : QGraphicsScene(parent)
    , _timeOfLastPulse(QDateTime::currentMSecsSinceEpoch())
{
    validateResolution(width, height);
    contextWidth = width;
    contextHeight = height;

    const qreal qWidth = static_cast<qreal>(width);
    const qreal qHeight = static_cast<qreal>(height);
    setSceneRect(QRectF(-padding, -padding, qWidth + 2.0 * padding, qHeight + 2.0 * padding));

    auto renderer = static_cast<CEGUI::OpenGLRendererBase*>(CEGUI::System::getSingleton().getRenderer());
    auto renderTarget = new CEGUI::OpenGLViewportTarget(*renderer, CEGUI::Rectf(0.f, 0.f, contextWidth, contextHeight));
    ceguiContext = &CEGUI::System::getSingleton().createGUIContext(*renderTarget);

    // Hide the CEGUI cursor until mouse input arrives so it does not sit in the top left corner
    ceguiContext->setCursorVisible(false);

    CEGUIManager::Instance().makeOpenGLContextCurrent();
    syncCEGUIDisplaySize();
    CEGUIManager::Instance().doneOpenGLContextCurrent();

    auto& globalEvents = CEGUI::GlobalEventSet::getSingleton();
    _elementMovedConnection = globalEvents.subscribeEvent(CEGUI::Element::EventNamespace + '/' + CEGUI::Element::EventMoved,
                                                          CEGUI::Event::Subscriber(&CEGUIGraphicsScene::onCEGUIElementTransformed, this));
    _elementRotatedConnection = globalEvents.subscribeEvent(CEGUI::Element::EventNamespace + '/' + CEGUI::Element::EventRotated,
                                                            CEGUI::Event::Subscriber(&CEGUIGraphicsScene::onCEGUIElementTransformed, this));

    // Finish the pending scene update now, because Qt 6 asserts if it is still pending in a hidden view
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
}

// CEGUI does not mark the context as dirty for a window that is only moved or rotated
bool CEGUIGraphicsScene::onCEGUIElementTransformed(const CEGUI::EventArgs& args)
{
    auto window = dynamic_cast<CEGUI::Window*>(static_cast<const CEGUI::ElementEventArgs&>(args).element);
    if (ceguiContext && window && window->getGUIContextPtr() == ceguiContext) ceguiContext->markAsDirty();
    return false;
}

CEGUIGraphicsScene::~CEGUIGraphicsScene()
{
    if (_fbo)
    {
        CEGUIManager::Instance().makeOpenGLContextCurrent();
        delete _fbo;
        CEGUIManager::Instance().doneOpenGLContextCurrent();
    }

    if (ceguiContext)
    {
        auto renderTarget = &ceguiContext->getRenderTarget();
        CEGUI::System::getSingleton().destroyGUIContext(*ceguiContext);
        delete renderTarget;
    }
}

void CEGUIGraphicsScene::setCEGUIDisplaySize(float width, float height)
{
    validateResolution(width, height);

    if (qFuzzyCompare(contextWidth, width) && qFuzzyCompare(contextHeight, height)) return;

    contextWidth = width;
    contextHeight = height;

    const qreal qWidth = static_cast<qreal>(width);
    const qreal qHeight = static_cast<qreal>(height);
    setSceneRect(QRectF(-padding, -padding, qWidth + 2.0 * padding, qHeight + 2.0 * padding));

    auto& renderTarget = ceguiContext->getRenderTarget();
    auto area = renderTarget.getArea();
    area.setSize(CEGUI::Sizef(contextWidth, contextHeight));
    renderTarget.setArea(area);

    CEGUIManager::Instance().makeOpenGLContextCurrent();
    syncCEGUIDisplaySize();
    CEGUIManager::Instance().doneOpenGLContextCurrent();

    update();
}

// Scales auto-scaled images and fonts for the resolution of this scene.
// CEGUI has one display size for all scenes (so another scene may have changed it)
void CEGUIGraphicsScene::syncCEGUIDisplaySize()
{
    auto& system = CEGUI::System::getSingleton();
    const CEGUI::Sizef size(contextWidth, contextHeight);
    if (system.getRenderer()->getDisplaySize() == size) return;

    try
    {
        system.notifyDisplaySizeChanged(size);
    }
    catch (const std::exception& e)
    {
        reportRenderingError(e.what(), _lastRenderingError);
    }
}

// Lets CEGUI update animations, blinking carets and the like
void CEGUIGraphicsScene::injectCEGUITime()
{
    if (!ceguiContext) return;

    // Inject the time passed since the last call all at once
    const qint64 currTime = QDateTime::currentMSecsSinceEpoch();
    const float deltaSeconds = static_cast<float>(currTime - _timeOfLastPulse) / 1000.f;
    _timeOfLastPulse = currTime;
    try
    {
        CEGUI::System::getSingleton().injectTimePulse(deltaSeconds);
        ceguiContext->injectTimePulse(deltaSeconds);
        _lastTimePulseError.clear();
    }
    catch (const std::exception& e)
    {
        reportRenderingError(e.what(), _lastTimePulseError);
    }
}

// CEGUI does not mark the context as dirty for its cursor
static const CEGUI::Image* getVisibleCursor(const CEGUI::GUIContext& context)
{
    return context.isCursorVisible() ? context.getCursorImage() : nullptr;
}

bool CEGUIGraphicsScene::isCEGUIRedrawNeeded() const
{
    if (!ceguiContext) return false;
    if (ceguiContext->isDirty()) return true;

    const auto cursor = getVisibleCursor(*ceguiContext);
    return cursor != _drawnCursorImage || (cursor && ceguiContext->getCursorPosition() != _drawnCursorPosition);
}

// Renders CEGUI context to texture using FBO. All shared contexts can then access FBO texture.
void CEGUIGraphicsScene::drawCEGUIContextOffscreen()
{
    if (!ceguiContext) return;

    injectCEGUITime();
    drawCEGUIContextInternal();
    CEGUIManager::Instance().doneOpenGLContextCurrent();
}

// CEGUI may throw from updates and drawing, e.g. lazily parsed text with an unknown [image='...'] tag
// An exception should never leave a Qt paint event. A repeated error is reported only once.
void CEGUIGraphicsScene::reportRenderingError(const QString& message, QString& lastError)
{
    if (message == lastError) return;
    lastError = message;

    if (auto logger = CEGUI::Logger::getSingletonPtr())
        logger->logEvent("CEED rendering error: " + CEGUIUtils::qStringToString(message), CEGUI::LoggingLevel::Error);
    if (auto mainWindow = qobject_cast<Application*>(qApp)->getMainWindow())
        mainWindow->setStatusMessage("CEGUI error: " + message);
}

QImage CEGUIGraphicsScene::getCEGUIScreenshot()
{
    if (!ceguiContext) return QImage();

    drawCEGUIContextInternal();
    if (!_fbo) return QImage();

    QImage result = _fbo->toImage();

    CEGUIManager::Instance().doneOpenGLContextCurrent();

    return result;
}

QList<QGraphicsItem*> CEGUIGraphicsScene::topLevelItems() const
{
    QList<QGraphicsItem*> ret;
    for (QGraphicsItem* item : items())
    {
        if (!item->parentItem())
            ret.push_back(item);
    }

    return ret;
}

bool CEGUIGraphicsScene::ensureDefaultFontExists()
{
    if (ceguiContext && ceguiContext->getDefaultFont()) return true;

    const auto* currentProject = CEGUIManager::Instance().getCurrentProject();
    if (!currentProject) return false;

    auto& fontManager = CEGUI::FontManager::getSingleton();
    const auto& fontRegistry = fontManager.getRegisteredFonts();
    CEGUI::Font* defaultFont = fontRegistry.empty() ? nullptr : fontRegistry.begin()->second;

    // If project has no fonts, offer the user to autocreate a default font
    if (!defaultFont)
    {
        auto ret = QMessageBox::question(qobject_cast<Application*>(qApp)->getMainWindow(),
                                         "Project has no fonts",
                                         "Do you want CEED to create a default font? Note that some widgets may render wrong without a font.\n",
                                         QMessageBox::Yes | QMessageBox::No,
                                         QMessageBox::Yes);
        if (ret != QMessageBox::Yes) return false;

        // Copy font source file if not exist
        const auto dstFontPath = currentProject->getResourceFilePath("DejaVuSans.ttf", "fonts");
        if (!QFileInfo(dstFontPath).exists())
        {
            const auto srcFontPath = QDir(qApp->applicationDirPath()).filePath("data/fonts/DejaVuSans.ttf");
            if (!QFile(srcFontPath).copy(dstFontPath)) return false;
        }

        // Create CEGUI font object
        const QSizeF& resolution = currentProject->getDefaultResolution();
        try
        {
            defaultFont = &fontManager.createFreeTypeFont("Default", 14.f, CEGUI::FontSizeUnit::Pixels,
                true, "DejaVuSans.ttf", "fonts", CEGUI::AutoScaledMode::Disabled,
                CEGUI::Sizef(static_cast<float>(resolution.width()), static_cast<float>(resolution.height())));
        }
        catch (...)
        {
            return false;
        }

        // Save font XML description and add it to all schemes
        // FIXME: createFont() with family, size etc instead of this, add to particular schemes optionally!
        CEGUIManager::Instance().saveFont(*defaultFont, true);
    }

    if (ceguiContext) ceguiContext->setDefaultFont(defaultFont);
    return true;
}

void CEGUIGraphicsScene::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    // Ignore item interaction for rubber band selection in a CEGUIGraphicsView
    if (event->modifiers().testFlag(Qt::KeyboardModifier::ShiftModifier))
    {
        event->ignore();
        return;
    }

    // Accept right button click to preserve selected items for the context menu
    if (event->button() == Qt::RightButton)
    {
        event->accept();
        return;
    }

    QGraphicsScene::mousePressEvent(event);
}

// NB: it doesn't disable context, callers may need it for further operations
void CEGUIGraphicsScene::drawCEGUIContextInternal()
{
    if (!ceguiContext) return;

    CEGUIManager::Instance().ensureCEGUIInitialized();
    CEGUIManager::Instance().makeOpenGLContextCurrent();
    syncCEGUIDisplaySize();

    // FBO is not per-view at least for now because we render only one CEGUI view at a time anyway
    const int w = static_cast<int>(contextWidth);
    const int h = static_cast<int>(contextHeight);
    if (!_fbo || _fbo->size().width() != w || _fbo->size().height() != h)
    {
        if (_fbo) delete _fbo;
        _fbo = new QOpenGLFramebufferObject(w, h);
    }

    if (_fbo->bind())
    {
        auto gl = QOpenGLContext::currentContext()->functions();
        gl->glClearColor(0.f, 0.f, 0.f, 0.f);
        gl->glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        auto renderer = CEGUI::System::getSingleton().getRenderer();
        renderer->beginRendering();
        try
        {
            ceguiContext->draw();
            _lastRenderingError.clear();
        }
        catch (const std::exception& e)
        {
            reportRenderingError(e.what(), _lastRenderingError);
        }
        renderer->endRendering();

        _drawnCursorImage = getVisibleCursor(*ceguiContext);
        _drawnCursorPosition = ceguiContext->getCursorPosition();

        _fbo->release();
    }
}
