#ifndef CEGUIManager_H
#define CEGUIManager_H
#include "qstring.h"
#include "qimage.h"
#include <memory>
#include <functional>
#include <CEGUI/views/StandardItemModel.h>

// A singleton CEGUI manager class controls the loaded project and encapsulates a running CEGUI instance.
// Right now CEGUI can only be instantiated once because it's full of singletons. This might change in the
// future though, then CEGUI instance may be allocated per project.

class CEGUIProject;
class QtnEnumInfo;
class QOpenGLContext;
class QOffscreenSurface;
class QSurface;
class RedirectingCEGUILogger;
class CEGUIDebugInfo;

class CEGUIManager
{
public:

    static QString ceedProjectExtension() { return "ceed"; }
    static QString getEditorIDStringPrefix() { return "ceed_internal-"; }

    CEGUIManager();
    CEGUIManager(const CEGUIManager&) = delete;
    ~CEGUIManager();

    CEGUIManager& operator =(const CEGUIManager&) = delete;

    static CEGUIManager& Instance()
    {
        static CEGUIManager mgr;
        return mgr;
    }

    void shutdown();

    CEGUIProject* createProject(const QString& filePath, bool createResourceDirs);
    void loadProject(const QString& filePath);
    void unloadProject();
    bool isProjectLoaded() const { return currentProject != nullptr; }
    CEGUIProject* getCurrentProject() const { return currentProject.get(); }

    QStringList getAvailableSkins() const;
    QStringList getAvailableFonts() const;
    bool saveFont(CEGUI::Font& font, bool addToSchemes) const;
    QStringList getAvailableImages() const;
    void getAvailableWidgetsBySkin(std::map<QString, QStringList>& out) const;
    const QImage* getWidgetPreviewImage(const QString& widgetType, int previewWidth = 0, int previewHeight = 0);

    bool syncProjectToCEGUIInstance();
    void ensureCEGUIInitialized();
    bool makeOpenGLContextCurrent();
    void doneOpenGLContextCurrent();

    // Makes CEGUI's OpenGL context current for a scope and restores the previous context on exit
    class ScopedOpenGLContext
    {
    public:

        ScopedOpenGLContext();
        ~ScopedOpenGLContext();
        ScopedOpenGLContext(const ScopedOpenGLContext&) = delete;
        ScopedOpenGLContext& operator=(const ScopedOpenGLContext&) = delete;

    private:

        QOpenGLContext* _prevContext = nullptr;
        QSurface* _prevSurface = nullptr;
        bool _switched = false;
    };
    void showDebugInfo();

    // Property framework support
    const QtnEnumInfo& enumHorizontalAlignment();
    const QtnEnumInfo& enumVerticalAlignment();
    const QtnEnumInfo& enumAspectMode();
    const QtnEnumInfo& enumDefaultParagraphDirection();
    const QtnEnumInfo& enumWindowUpdateMode();
    const QtnEnumInfo& enumHorizontalFormatting();
    const QtnEnumInfo& enumVerticalFormatting();
    const QtnEnumInfo& enumHorizontalTextFormatting();
    const QtnEnumInfo& enumVerticalTextFormatting();
    const QtnEnumInfo& enumItemListBaseSortMode();
    const QtnEnumInfo& enumViewSortMode();
    const QtnEnumInfo& enumScrollbarDisplayMode();
    const QtnEnumInfo& enumTabPanePosition();
    const QtnEnumInfo& enumTextInputMode();
    const QtnEnumInfo& enumSelectionMode();
    const QtnEnumInfo& enumSortDirection();
    const QtnEnumInfo& enumMenubarDirection();

protected:

    void cleanCEGUIResources();
    void initializePreviewWidgetSpecific(CEGUI::Window* widgetInstance, const QString& widgetType);

    QOpenGLContext* glContext = nullptr;
    QOffscreenSurface* surface = nullptr;
    RedirectingCEGUILogger* logger = nullptr;
    CEGUIDebugInfo* debugInfo = nullptr;

    std::map<QString, QImage> _widgetPreviewCache;
    CEGUI::StandardItemModel _listItemModel;

    QtnEnumInfo* _enumHorizontalAlignment = nullptr;
    QtnEnumInfo* _enumVerticalAlignment = nullptr;
    QtnEnumInfo* _enumAspectMode = nullptr;
    QtnEnumInfo* _enumDefaultParagraphDirection = nullptr;
    QtnEnumInfo* _enumWindowUpdateMode = nullptr;
    QtnEnumInfo* _enumHorizontalFormatting = nullptr;
    QtnEnumInfo* _enumVerticalFormatting = nullptr;
    QtnEnumInfo* _enumHorizontalTextFormatting = nullptr;
    QtnEnumInfo* _enumVerticalTextFormatting = nullptr;
    QtnEnumInfo* _enumItemListBaseSortMode = nullptr;
    QtnEnumInfo* _enumViewSortMode = nullptr;
    QtnEnumInfo* _enumScrollbarDisplayMode = nullptr;
    QtnEnumInfo* _enumTabPanePosition = nullptr;
    QtnEnumInfo* _enumTextInputMode = nullptr;
    QtnEnumInfo* _enumSelectionMode = nullptr;
    QtnEnumInfo* _enumSortDirection = nullptr;
    QtnEnumInfo* _enumMenubarDirection = nullptr;

    std::unique_ptr<CEGUIProject> currentProject;
    bool initialized = false;
};

#endif // CEGUIManager_H
