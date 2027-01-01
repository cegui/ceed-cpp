#include "src/editors/layout/LayoutUndoCommands.h"
#include "src/editors/layout/LayoutVisualMode.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/layout/WidgetHierarchyDockWidget.h"
#include "src/ui/layout/WidgetHierarchyItem.h"
#include "src/cegui/CEGUIManager.h"
#include "src/cegui/CEGUIUtils.h"
#include <CEGUI/widgets/GridLayoutContainer.h>
#include <CEGUI/widgets/TabControl.h>
#include <CEGUI/WindowRendererManager.h>
#include <CEGUI/WindowFactoryManager.h>
#include <CEGUI/WindowManager.h>
#include <CEGUI/CoordConverter.h>
#include <qtreeview.h>
#include <qmessagebox.h>
#include <qtimer.h>
#include <qiodevice.h>

static LayoutManipulator* findManipulator(LayoutVisualMode& visualMode, const QString& path)
{
    auto manipulator = visualMode.getScene()->getManipulatorByPath(path);
    if (!manipulator)
        qWarning("Layout undo: widget '%s' not found", qPrintable(path));
    return manipulator;
}

static LayoutManipulator* CreateManipulatorFromDataStream(LayoutVisualMode& visualMode, LayoutManipulator* parent,
                                                          QDataStream& stream, size_t index = std::numeric_limits<size_t>().max())
{
    LayoutManipulator* manipulator;

    if (parent)
    {
        CEGUI::Window* widget = CEGUIUtils::deserializeWidget(stream, parent->getWidget(), index);
        assert(widget);
        if (!widget) return nullptr;

        // Insertion of the new child into GLC might result in its growing
        if (auto glc = dynamic_cast<CEGUI::GridLayoutContainer*>(parent->getWidget()))
        {
            if (glc->isAutoGrowing())
                parent->updatePropertiesFromWidget({"GridWidth", "GridHeight"});
        }

        manipulator = parent->createChildManipulator(widget);
    }
    else
    {
        // No parent, root widget
        CEGUI::Window* widget = CEGUIUtils::deserializeWidget(stream, nullptr);
        assert(widget);
        if (!widget) return nullptr;

        manipulator = new LayoutManipulator(visualMode, nullptr, widget);
        visualMode.setRootWidgetManipulator(manipulator);
    }

    manipulator->createChildManipulators(true, false, true);
    manipulator->updateFromWidget(false, true);
    manipulator->setSelected(true);

    return manipulator;
}

void GridStates::save(LayoutVisualMode& visualMode, const QString& path)
{
    auto manipulator = visualMode.getScene()->getManipulatorByPath(path);
    auto grid = manipulator ? dynamic_cast<CEGUI::GridLayoutContainer*>(manipulator->getWidget()) : nullptr;
    if (!grid || std::any_of(_grids.begin(), _grids.end(), [&path](const Grid& g) { return g.path == path; })) return;

    Grid state{ path, grid->getGridWidth(), grid->getGridHeight(), {} };
    for (size_t i = 0; i < grid->getChildCount(); ++i)
    {
        auto child = grid->getChildAtIndex(i);
        state.cells.push_back(child->isAutoWindow() ? CEGUI::String() : child->getName());
    }
    _grids.push_back(std::move(state));
}

// Expects the same widgets to be in the grid as when it was saved
void GridStates::restore(LayoutVisualMode& visualMode)
{
    for (const auto& state : _grids)
    {
        auto manipulator = visualMode.getScene()->getManipulatorByPath(state.path);
        auto grid = manipulator ? dynamic_cast<CEGUI::GridLayoutContainer*>(manipulator->getWidget()) : nullptr;
        if (!grid) continue;

        // Growing only appends cells so the indices are valid before the grid dimensions are restored
        for (size_t i = 0; i < state.cells.size() && i < grid->getChildCount(); ++i)
        {
            if (state.cells[i].empty() || !grid->isChild(state.cells[i])) continue;
            const size_t current = grid->getChildIndex(grid->getChild(state.cells[i]));
            if (current != i) grid->swapChildren(current, i);
        }

        if (grid->getGridWidth() != state.width || grid->getGridHeight() != state.height)
            grid->setGridDimensions(state.width, state.height);

        manipulator->updateFromWidget(true, true);
        manipulator->updatePropertiesFromWidget({"GridWidth", "GridHeight"});
    }

    _grids.clear();
}

LayoutMoveCommand::LayoutMoveCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records)
    : _visualMode(visualMode)
    , _records(std::move(records))
{
    if (_records.size() == 1)
        setText(QString("Move '%1'").arg(_records[0].path));
    else
        setText(QString("Move %1 widgets'").arg(_records.size()));
}

void LayoutMoveCommand::undo()
{
    QUndoCommand::undo();

    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        manipulator->getWidget()->setPosition(rec.oldPos);
        manipulator->updateFromWidget(false, true);

        // In case the pixel position didn't change but the absolute and negative components changed and canceled each other out
        manipulator->update();

        manipulator->updatePropertiesFromWidget({"Position", "Area"});
    }
}

void LayoutMoveCommand::redo()
{
    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        manipulator->getWidget()->setPosition(rec.newPos);
        manipulator->updateFromWidget(false, true);

        // In case the pixel position didn't change but the absolute and negative components changed and canceled each other out
        manipulator->update();

        manipulator->updatePropertiesFromWidget({"Position", "Area"});
    }

    QUndoCommand::redo();
}

bool LayoutMoveCommand::mergeWith(const QUndoCommand* other)
{
    const LayoutMoveCommand* otherCmd = dynamic_cast<const LayoutMoveCommand*>(other);
    if (!otherCmd) return false;

    // It is nearly impossible to do the delta guesswork right, the parent might get resized etc,
    // it might be possible in this exact scenario (no resizes) but in the generic one it's a pain
    // and can't be done consistently, so I don't even try and just merge if the paths match

    const bool sameSet = std::is_permutation(_records.cbegin(), _records.cend(), otherCmd->_records.cbegin(), otherCmd->_records.cend(),
        [](const Record& a, const Record& b)
    {
        return a.path == b.path;
    });

    if (!sameSet) return false;

    for (auto& rec : _records)
    {
        const QString& path = rec.path;
        auto it = std::find_if(otherCmd->_records.begin(), otherCmd->_records.end(), [&path](const Record& otherRec)
        {
            return otherRec.path == path;
        });
        assert(it != otherCmd->_records.end());

        rec.newPos = it->newPos;
    }

    return true;
}

//---------------------------------------------------------------------

LayoutResizeCommand::LayoutResizeCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records)
    : _visualMode(visualMode)
    , _records(std::move(records))
{
    if (_records.size() == 1)
        setText(QString("Resize '%1'").arg(_records[0].path));
    else
        setText(QString("Resize %1 widgets'").arg(_records.size()));
}

void LayoutResizeCommand::undo()
{
    QUndoCommand::undo();

    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        CEGUIUtils::setWidgetArea(manipulator->getWidget(), rec.oldPos, rec.oldSize);
        manipulator->updateFromWidget(false, true);

        // In case the pixel position didn't change but the absolute and negative components changed and canceled each other out
        manipulator->update();

        manipulator->updatePropertiesFromWidget({"Size", "Position", "Area"});
    }
}

void LayoutResizeCommand::redo()
{
    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        CEGUIUtils::setWidgetArea(manipulator->getWidget(), rec.newPos, rec.newSize);
        manipulator->updateFromWidget(false, true);

        // In case the pixel position didn't change but the absolute and negative components changed and canceled each other out
        manipulator->update();

        manipulator->updatePropertiesFromWidget({"Size", "Position", "Area"});
    }

    QUndoCommand::redo();
}

bool LayoutResizeCommand::mergeWith(const QUndoCommand* other)
{
    const LayoutResizeCommand* otherCmd = dynamic_cast<const LayoutResizeCommand*>(other);
    if (!otherCmd) return false;

    // It is nearly impossible to do the delta guesswork right, the parent might get resized etc,
    // it might be possible in this exact scenario (no resizes) but in the generic one it's a pain
    // and can't be done consistently, so I don't even try and just merge if the paths match

    const bool sameSet = std::is_permutation(_records.cbegin(), _records.cend(), otherCmd->_records.cbegin(), otherCmd->_records.cend(),
        [](const Record& a, const Record& b)
    {
        return a.path == b.path;
    });

    if (!sameSet) return false;

    for (auto& rec : _records)
    {
        const QString& path = rec.path;
        auto it = std::find_if(otherCmd->_records.begin(), otherCmd->_records.end(), [&path](const Record& otherRec)
        {
            return otherRec.path == path;
        });
        assert(it != otherCmd->_records.end());

        rec.newPos = it->newPos;
        rec.newSize = it->newSize;
    }

    return true;
}

//---------------------------------------------------------------------

LayoutDeleteCommand::LayoutDeleteCommand(LayoutVisualMode& visualMode, QStringList&& paths)
    : _visualMode(visualMode)
{
    CEGUIUtils::removeNestedPaths(paths);

    for (const QString& path : paths)
    {
        auto manipulator = _visualMode.getScene()->getManipulatorByPath(path);
        if (!manipulator)
        {
            assert(false);
            continue;
        }

        Record rec;
        rec.path = path;
        rec.indexInParent = manipulator->getWidgetIndexInParent();

        // Serialize deleted hierarchy for undo
        QDataStream stream(&rec.data, QIODevice::WriteOnly);
        CEGUIUtils::serializeWidget(*manipulator->getWidget(), stream, true);

        _records.push_back(std::move(rec));
    }

    // Sort by indexInParent asc for insertion in undo
    std::sort(_records.begin(), _records.end(), [](const Record& a, const Record& b)
    {
        return a.indexInParent < b.indexInParent;
    });

    if (paths.size() == 1)
        setText(QString("Delete '%1'").arg(paths[0]));
    else
        setText(QString("Delete %1 widgets'").arg(paths.size()));
}

void LayoutDeleteCommand::undo()
{
    QUndoCommand::undo();

    for (auto& rec : _records)
    {
        const int sepPos = rec.path.lastIndexOf('/');
        LayoutManipulator* parent = nullptr;
        if (sepPos >= 0)
        {
            parent = findManipulator(_visualMode, rec.path.left(sepPos));
            if (!parent) continue;
        }

        QDataStream stream(&rec.data, QIODevice::ReadOnly);
        CreateManipulatorFromDataStream(_visualMode, parent, stream, rec.indexInParent);
    }

    _visualMode.getHierarchyDockWidget()->refresh();
}

void LayoutDeleteCommand::redo()
{
    for (const auto& rec : _records)
        _visualMode.getScene()->deleteWidgetByPath(rec.path);

    _visualMode.getScene()->updatePropertySet();

    QUndoCommand::redo();
}

//---------------------------------------------------------------------

LayoutCreateCommand::LayoutCreateCommand(LayoutVisualMode& visualMode, const QString& parentPath,
                                         const QString& type, size_t indexInParent)
    : _visualMode(visualMode)
    , _parentPath(parentPath)
    , _type(type)
    , _indexInParent(indexInParent)
{
    generateName();
    setText(QString("Create '%1' of type '%2'").arg(_name, type));
}

LayoutCreateCommand::LayoutCreateCommand(LayoutVisualMode& visualMode, const QString& parentPath,
                                         const QString& type, QPointF scenePos, size_t indexInParent)
    : _visualMode(visualMode)
    , _parentPath(parentPath)
    , _type(type)
    , _scenePos(scenePos)
    , _indexInParent(indexInParent)
    , _useScenePos(true)
{
    generateName();
    setText(QString("Create '%1' of type '%2' at (%3; %4)").arg(_name).arg(type).arg(scenePos.x()).arg(scenePos.y()));
}

void LayoutCreateCommand::generateName()
{
    if (_type == "DefaultWindow" && _parentPath.isEmpty())
    {
        // Special case - root widget. Setup it with most useful parameters.
        // Naming convention is from docs:
        // http://static.cegui.org.uk/docs/0.8.7/window_tutorial.html
        _name = "root";
        // can instead use: widgetName = QFileInfo(_visualMode.getEditor().getFilePath()).baseName();
    }
    else
    {
        const int sepPos = _type.lastIndexOf('/');
        _name = (sepPos < 0) ? _type : _type.mid(sepPos + 1);
        if (!_parentPath.isEmpty())
        {
            if (LayoutManipulator* parent = findManipulator(_visualMode, _parentPath))
                _name = CEGUIUtils::getUniqueChildWidgetName(*parent->getWidget(), _name);
        }
    }
}

void LayoutCreateCommand::undo()
{
    QUndoCommand::undo();
    _visualMode.getScene()->deleteWidgetByPath(_fullPath);
    _grids.restore(_visualMode);
    _visualMode.getScene()->updatePropertySet();
}

void LayoutCreateCommand::redo()
{
    // Most of (but not all) widgets require a font to be rendered properly
    _visualMode.getScene()->ensureDefaultFontExists();

    LayoutManipulator* parent = nullptr;
    if (!_parentPath.isEmpty())
    {
        parent = findManipulator(_visualMode, _parentPath);
        if (!parent)
        {
            QUndoCommand::redo();
            return;
        }
    }

    CEGUIManager::ScopedOpenGLContext glGuard;
    CEGUI::Window* widget = CEGUI::WindowManager::getSingleton().createWindow(
                CEGUIUtils::qStringToString(_type), CEGUIUtils::qStringToString(_name));

    // Disable maximum size by default
    widget->setMaxSize(CEGUI::USize(CEGUI::UDim(0.f, 0.f), CEGUI::UDim(0.f, 0.f)));

    _grids.save(_visualMode, _parentPath);

    // Setup position and size of the new widget
    if (_type == "DefaultWindow" && !parent)
    {
        // Special case - root widget. Setup it with most useful parameters.
        CEGUIUtils::setWidgetArea(widget,
                                  CEGUI::UVector2(CEGUI::UDim(0.f, 0.f), CEGUI::UDim(0.f, 0.f)),
                                  CEGUI::USize(CEGUI::UDim(1.f, 0.f), CEGUI::UDim(1.f, 0.f)));
        widget->setCursorPassThroughEnabled(true);
    }
    else
    {
        if (_useScenePos)
        {
            // Convert once because the parent may have moved before a later redo
            _useScenePos = false;
            _localPos = glm::vec2(static_cast<float>(_scenePos.x()), static_cast<float>(_scenePos.y()));
            if (parent)
                _localPos -= parent->getWidget()->getChildContentArea(widget->isNonClient()).get().getPosition();
        }

        // If the size is 0x0, the widget will be hard to deal with, lets fix that in that case
        const auto size = (widget->getSize() == CEGUI::USize(CEGUI::UDim(0.f, 0.f), CEGUI::UDim(0.f, 0.f))) ?
                    CEGUI::USize(CEGUI::UDim(0.f, 50.f), CEGUI::UDim(0.f, 50.f)) :
                    widget->getSize();

        // Place new window at the requested point in context coords and fix the size if required
        CEGUIUtils::setWidgetArea(widget,
                                  CEGUI::UVector2(CEGUI::UDim(0.f, _localPos.x), CEGUI::UDim(0.f, _localPos.y)),
                                  size);
    }

    // Create GLC capable to accept children
    if (auto glc = dynamic_cast<CEGUI::GridLayoutContainer*>(widget))
    {
        glc->setAutoGrowing(true);
        glc->setRowMajor(true);
        glc->setGridWidth(2);
    }

    LayoutManipulator* manipulator;
    if (parent)
    {
        CEGUIUtils::setupNewChild(*parent->getWidget(), *widget);
        // Insert first to get valid GUI context for the widget
        CEGUIUtils::insertChild(parent->getWidget(), widget, _indexInParent);
        manipulator = parent->createChildManipulator(widget);

        // Insertion of the new child into GLC might result in its growing
        if (auto glc = dynamic_cast<CEGUI::GridLayoutContainer*>(parent->getWidget()))
        {
            if (glc->isAutoGrowing())
                parent->updatePropertiesFromWidget({"GridWidth", "GridHeight"});
        }
    }
    else
    {
        manipulator = new LayoutManipulator(_visualMode, nullptr, widget);
        _visualMode.setRootWidgetManipulator(manipulator);
    }

    manipulator->updateFromWidget(true, true);
    manipulator->createChildManipulators(true, false, true);

    // Make only the new widget selected. It is moved to front inside setSelected().
    _visualMode.getScene()->clearSelection();
    _visualMode.getHierarchyDockWidget()->getTreeView()->clearSelection();
    manipulator->setSelected(true);

    _visualMode.getHierarchyDockWidget()->refresh();

    // Stored for undo(), because we can't be sure it is equal to _parentPath + '/' + _name.
    // E.g. TabControl adds its children into an auto content pane.
    _fullPath = manipulator->getWidgetPath();

    QUndoCommand::redo();
}

//---------------------------------------------------------------------

LayoutPropertyEditCommand::LayoutPropertyEditCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records,
                                                     const QString& propertyName, size_t multiChangeId)
    : _visualMode(visualMode)
    , _records(std::move(records))
    , _propertyName(CEGUIUtils::qStringToString(propertyName))
    , _multiChangeId(multiChangeId)
    , _invalidValue(false)
{
    refreshText();
}

void LayoutPropertyEditCommand::undo()
{
    QUndoCommand::undo();

    QStringList properties;
    fillInfluencedPropertyList(properties);

    for (const auto& rec : _records)
        setProperty(rec.path, rec.oldValue, properties);

    for (const auto& path : _surfaceEnabled)
    {
        auto manipulator = findManipulator(_visualMode, path);
        if (!manipulator) continue;
        CEGUIUtils::setWidgetProperty(manipulator->getWidget(), "AutoRenderingSurface", "false");
        manipulator->updatePropertiesFromWidget({"AutoRenderingSurface"});
    }
    _surfaceEnabled.clear();
}

void LayoutPropertyEditCommand::redo()
{
    QStringList properties;
    fillInfluencedPropertyList(properties);

    // CEGUI enables AutoRenderingSurface when a widget is rotated
    const bool isRotation = (_propertyName == "Rotation");
    if (isRotation) properties.append("AutoRenderingSurface");

    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        const bool hadSurface = manipulator->getWidget()->isUsingAutoRenderingSurface();
        setProperty(rec.path, rec.newValue, properties);
        if (isRotation && !hadSurface && manipulator->getWidget()->isUsingAutoRenderingSurface())
            _surfaceEnabled.insert(rec.path);
    }

    QUndoCommand::redo();
}

bool LayoutPropertyEditCommand::mergeWith(const QUndoCommand* other)
{
    const LayoutPropertyEditCommand* otherCmd = dynamic_cast<const LayoutPropertyEditCommand*>(other);
    if (!otherCmd) return false;

    // Can merge only the same property
    if (_propertyName != otherCmd->_propertyName) return false;

    // Multiproperty merge (one action for all targets in the multiselection)
    if (_multiChangeId > 0 && _multiChangeId == otherCmd->_multiChangeId)
    {
        for (const auto& otherRec : otherCmd->_records)
        {
            auto it = std::find_if(_records.cbegin(), _records.cend(), [&otherRec](const Record& rec)
            {
                return rec.path == otherRec.path;
            });

            if (it == _records.cend())
                _records.push_back(otherRec);
        }
        _surfaceEnabled.insert(otherCmd->_surfaceEnabled.begin(), otherCmd->_surfaceEnabled.end());
        refreshText();
        return true;
    }

    // Rotation changes too frequently when edit with a spinner, merge them
    // NB: due to multiproperty merging nature the best we can do is to break merging when single/multi mode changes.
    //     Sometimes the new multiselection may be partially merged to the previous command but it's ok for now.
    if (_propertyName == "Rotation" && (!!_multiChangeId == !!otherCmd->_multiChangeId))
    {
        // If the new command contains unknown objects it can't be merged
        for (const auto& otherRec : otherCmd->_records)
        {
            auto it = std::find_if(_records.begin(), _records.end(), [&otherRec](const Record& rec)
            {
                return rec.path == otherRec.path;
            });
            if (it == _records.cend()) return false;
        }

        for (const auto& otherRec : otherCmd->_records)
        {
            auto it = std::find_if(_records.begin(), _records.end(), [&otherRec](const Record& rec)
            {
                return rec.path == otherRec.path;
            });

            if (it != _records.cend())
                it->newValue = otherRec.newValue;
            else
                _records.push_back(otherRec);
        }

        _surfaceEnabled.insert(otherCmd->_surfaceEnabled.begin(), otherCmd->_surfaceEnabled.end());
        refreshText();
        return true;
    }

    // We don't merge subsequent property changes intentionally to have a full history
    return false;
}

void LayoutPropertyEditCommand::setProperty(const QString& widgetPath, const CEGUI::String& value, const QStringList& propertiesToUpdate)
{
    auto manipulator = findManipulator(_visualMode, widgetPath);
    if (!manipulator) return;

    const CEGUI::String oldValue = manipulator->getWidget()->getProperty(_propertyName);
    if (oldValue == value) return;

    try
    {
        // CEGUI destroys the old renderer with its settings before rejecting an unknown name
        if (_propertyName == "WindowRenderer" && !CEGUI::WindowRendererManager::getSingleton().isFactoryPresent(value))
            throw std::runtime_error("Unknown window renderer '" + CEGUIUtils::stringToQString(value).toStdString() + "'");

        // CEGUI accepts any TabButtonType and fails later when a tab is added
        if (_propertyName == "TabButtonType" && !value.empty() && !CEGUI::WindowFactoryManager::getSingleton().isFactoryPresent(value))
            throw std::runtime_error("Unknown widget type '" + CEGUIUtils::stringToQString(value).toStdString() + "'");

        CEGUIUtils::setWidgetProperty(manipulator->getWidget(), _propertyName, value);
        manipulator->updateFromWidget(false, true);
        manipulator->update();
        manipulator->updatePropertiesFromWidget(propertiesToUpdate);
        _invalidValue = false;
    }
    catch (const std::exception& e)
    {
        _invalidValue = true;

        // CEGUI may have changed the property before throwing
        try
        {
            if (manipulator->getWidget()->getProperty(_propertyName) != oldValue)
                CEGUIUtils::setWidgetProperty(manipulator->getWidget(), _propertyName, oldValue);
        }
        catch (const std::exception&) {}

        // Restore previous value
        manipulator->updatePropertiesFromWidget({ CEGUIUtils::stringToQString(_propertyName) });

        // Synchronous message box leads to a crash here
        QString reason = e.what();
        QTimer::singleShot(0, [reason]()
        {
            QMessageBox::warning(nullptr, "Can't set property", reason);
        });
    }
}

// Some properties are related to others so that when one changes, the others change too.
// The following ensures that notifications are sent about the related properties as well.
// TODO: move to CEGUIUtils and use in CEGUIUtils::setWidgetProperty?
void LayoutPropertyEditCommand::fillInfluencedPropertyList(QStringList& list)
{
    list.append(CEGUIUtils::stringToQString(_propertyName));

    if (_propertyName == "Size" || _propertyName == "Position")
        list.append("Area");
    else if (_propertyName == "Area")
        list.append({"Position", "Size"});
    else if (_propertyName == "Name")
        list.append("NamePath");
    else if (_propertyName == "NamePath")
        list.append("Name");
}

void LayoutPropertyEditCommand::refreshText()
{
    const QString propertyName = CEGUIUtils::stringToQString(_propertyName);
    if (_records.size() == 1)
        setText(QString("Change '%1' in '%2'").arg(propertyName, _records[0].path));
    else
        setText(QString("Change '%1' in %2 widgets").arg(propertyName).arg(_records.size()));
}

//---------------------------------------------------------------------

LayoutHorizontalAlignCommand::LayoutHorizontalAlignCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records, CEGUI::HorizontalAlignment newAlignment)
    : _visualMode(visualMode)
    , _records(std::move(records))
    , _newAlignment(newAlignment)
{
    refreshText();
}

void LayoutHorizontalAlignCommand::undo()
{
    QUndoCommand::undo();

    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        manipulator->getWidget()->setHorizontalAlignment(rec.oldAlignment);
        manipulator->updateFromWidget();

        manipulator->updatePropertiesFromWidget({"HorizontalAlignment"});
    }
}

void LayoutHorizontalAlignCommand::redo()
{
    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        manipulator->getWidget()->setHorizontalAlignment(_newAlignment);
        manipulator->updateFromWidget();

        manipulator->updatePropertiesFromWidget({"HorizontalAlignment"});
    }

    QUndoCommand::redo();
}

bool LayoutHorizontalAlignCommand::mergeWith(const QUndoCommand* other)
{
    const LayoutHorizontalAlignCommand* otherCmd = dynamic_cast<const LayoutHorizontalAlignCommand*>(other);
    if (!otherCmd) return false;

    const bool sameSet = std::is_permutation(_records.cbegin(), _records.cend(), otherCmd->_records.cbegin(), otherCmd->_records.cend(),
        [](const Record& a, const Record& b)
    {
        return a.path == b.path;
    });

    if (!sameSet) return false;

    _newAlignment = otherCmd->_newAlignment;
    refreshText();
    return true;
}

void LayoutHorizontalAlignCommand::refreshText()
{
    QString alignStr;
    switch (_newAlignment)
    {
        case CEGUI::HorizontalAlignment::Left: alignStr = "left"; break;
        case CEGUI::HorizontalAlignment::Centre: alignStr = "center"; break;
        case CEGUI::HorizontalAlignment::Right: alignStr = "right"; break;
    }

    if (_records.size() == 1)
        setText(QString("Horizontally align '%1' %2").arg(_records[0].path, alignStr));
    else
        setText(QString("Horizontally align %1 widgets %2").arg(_records.size()).arg(alignStr));
}

//---------------------------------------------------------------------

LayoutVerticalAlignCommand::LayoutVerticalAlignCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records, CEGUI::VerticalAlignment newAlignment)
    : _visualMode(visualMode)
    , _records(std::move(records))
    , _newAlignment(newAlignment)
{
    refreshText();
}

void LayoutVerticalAlignCommand::undo()
{
    QUndoCommand::undo();

    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        manipulator->getWidget()->setVerticalAlignment(rec.oldAlignment);
        manipulator->updateFromWidget();

        manipulator->updatePropertiesFromWidget({"VerticalAlignment"});
    }
}

void LayoutVerticalAlignCommand::redo()
{
    for (const auto& rec : _records)
    {
        auto manipulator = findManipulator(_visualMode, rec.path);
        if (!manipulator) continue;
        manipulator->getWidget()->setVerticalAlignment(_newAlignment);
        manipulator->updateFromWidget();

        manipulator->updatePropertiesFromWidget({"VerticalAlignment"});
    }

    QUndoCommand::redo();
}

bool LayoutVerticalAlignCommand::mergeWith(const QUndoCommand* other)
{
    const LayoutVerticalAlignCommand* otherCmd = dynamic_cast<const LayoutVerticalAlignCommand*>(other);
    if (!otherCmd) return false;

    const bool sameSet = std::is_permutation(_records.cbegin(), _records.cend(), otherCmd->_records.cbegin(), otherCmd->_records.cend(),
        [](const Record& a, const Record& b)
    {
        return a.path == b.path;
    });

    if (!sameSet) return false;

    _newAlignment = otherCmd->_newAlignment;
    refreshText();
    return true;
}

void LayoutVerticalAlignCommand::refreshText()
{
    QString alignStr;
    switch (_newAlignment)
    {
        case CEGUI::VerticalAlignment::Top: alignStr = "top"; break;
        case CEGUI::VerticalAlignment::Centre: alignStr = "center"; break;
        case CEGUI::VerticalAlignment::Bottom: alignStr = "bottom"; break;
    }

    if (_records.size() == 1)
        setText(QString("Vertically align '%1' %2").arg(_records[0].path, alignStr));
    else
        setText(QString("Vertically align %1 widgets %2").arg(_records.size()).arg(alignStr));
}

//---------------------------------------------------------------------

LayoutMoveInHierarchyCommand::LayoutMoveInHierarchyCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records, const QString& newParentPath)
    : _visualMode(visualMode)
    , _records(std::move(records))
    , _newParentPath(newParentPath)
{
    // Only one root widget can exist, and it can't be reparented
    _records.erase(std::remove_if(_records.begin(), _records.end(), [this](const Record& rec)
    {
        return !_visualMode.getScene()->getManipulatorByPath(rec.oldParentPath);
    }), _records.end());

    // Sort by old child index to maintain predictable insertion order.
    // Otherwise it would depend on the order in which user selected items.
    std::sort(_records.begin(), _records.end(), [this](const Record& a, const Record& b)
    {
        // Inside a parent sort by index asc
        if (a.oldParentPath == b.oldParentPath)
            return a.oldChildIndex < b.oldChildIndex;

        // Force the target parent be the first processed
        if (a.oldParentPath == _newParentPath) return true;
        if (b.oldParentPath == _newParentPath) return false;

        // Otherwise sort by parent, no much difference in what exact order
        return a.oldParentPath < b.oldParentPath;
    });

    // Fix indices to take into account offsets that happen during the command execution.
    // We have only one target widget, it simplifies things a lot.
    size_t beforeTargetPos = 0;
    size_t afterTargetPos = 0;
    for (auto& rec : _records)
    {
        if (rec.oldParentPath == _newParentPath && rec.oldChildIndex < rec.newChildIndex)
        {
            rec.oldChildIndex -= beforeTargetPos;
            ++beforeTargetPos;
        }
        else
        {
            // All items from other parents are inserted after our own moved ones
            rec.newChildIndex += afterTargetPos;
            ++afterTargetPos;
        }

        // Remember initial position, size and visibility
        auto widget = _visualMode.getScene()->getManipulatorByPath(rec.oldParentPath + '/' + rec.oldName)->getWidget();
        rec.oldPos = widget->getPosition();
        rec.oldSize = widget->getSize();
        rec.oldVisible = widget->isVisible();
    }

    if (_records.size() == 1)
        setText(QString("Move '%1' in hierarchy").arg(_records[0].oldName));
    else
        setText(QString("Move %1 widgets in hierarchy").arg(_records.size()));
}

void LayoutMoveInHierarchyCommand::undo()
{
    QUndoCommand::undo();

    _visualMode.getScene()->clearSelection();
    _visualMode.getHierarchyDockWidget()->getTreeView()->clearSelection();

    for (auto it = _records.rbegin(); it != _records.rend(); ++it)
    {
        const auto& rec = *it;
        auto widgetManipulator = findManipulator(_visualMode, _newParentPath + '/' + rec.newName);
        auto oldParentManipulator = findManipulator(_visualMode, rec.oldParentPath);
        if (!widgetManipulator || !oldParentManipulator) continue;
        auto newParentManipulator = dynamic_cast<LayoutManipulator*>(widgetManipulator->parentItem());

        // Remove it from the current CEGUI parent widget
        if (oldParentManipulator != newParentManipulator)
            CEGUIUtils::removeChild(widgetManipulator->getWidget());

        // Rename it if necessary
        if (rec.oldName != rec.newName)
        {
            widgetManipulator->getWidget()->setName(CEGUIUtils::qStringToString(rec.oldName));
            widgetManipulator->updatePropertiesFromWidget({"Name"});
        }

        // Restore initial position, size and visibility
        {
            CEGUIUtils::setWidgetArea(widgetManipulator->getWidget(), rec.oldPos, rec.oldSize);
            widgetManipulator->getWidget()->setVisible(rec.oldVisible);
            widgetManipulator->updatePropertiesFromWidget({"Size", "Position", "Area", "Visible"});
        }

        if (oldParentManipulator != newParentManipulator)
        {
            // Add it to the old CEGUI parent widget and sort out the manipulators
            CEGUIUtils::addChild(oldParentManipulator->getWidget(), widgetManipulator->getWidget());
            widgetManipulator->setParentItem(oldParentManipulator);
            if (auto tabCtl = dynamic_cast<CEGUI::TabControl*>(oldParentManipulator->getWidget()); tabCtl && rec.oldVisible)
                tabCtl->setSelectedTab(widgetManipulator->getWidget()->getName());
            else
                widgetManipulator->getWidget()->setVisible(rec.oldVisible);
        }

        CEGUIUtils::moveChildToIndex(widgetManipulator->getWidget(), rec.oldChildIndex);

        // Update widget and its previous parent (the second is mostly for the layout container case)
        widgetManipulator->updateFromWidget(true, true);
        if (newParentManipulator) newParentManipulator->updateFromWidget(true, true);
    }

    _grids.restore(_visualMode);

    _visualMode.getHierarchyDockWidget()->refresh();
}

void LayoutMoveInHierarchyCommand::redo()
{
    _grids.save(_visualMode, _newParentPath);
    for (const auto& rec : _records)
        _grids.save(_visualMode, rec.oldParentPath);

    _visualMode.getScene()->clearSelection();
    _visualMode.getHierarchyDockWidget()->getTreeView()->clearSelection();

    for (const auto& rec : _records)
    {
        auto widgetManipulator = findManipulator(_visualMode, rec.oldParentPath + '/' + rec.oldName);
        auto newParentManipulator = findManipulator(_visualMode, _newParentPath);
        if (!widgetManipulator || !newParentManipulator) continue;
        auto oldParentManipulator = dynamic_cast<LayoutManipulator*>(widgetManipulator->parentItem());

        // Remove it from the current CEGUI parent widget
        if (oldParentManipulator != newParentManipulator)
            CEGUIUtils::removeChild(widgetManipulator->getWidget());

        // Rename it if necessary
        if (rec.oldName != rec.newName)
        {
            widgetManipulator->getWidget()->setName(CEGUIUtils::qStringToString(rec.newName));
            widgetManipulator->updatePropertiesFromWidget({"Name"});
        }

        if (oldParentManipulator != newParentManipulator)
        {
            // Add it to the new CEGUI parent widget and sort out the manipulators
            CEGUIUtils::addChild(newParentManipulator->getWidget(), widgetManipulator->getWidget());
            widgetManipulator->setParentItem(newParentManipulator);

            // Insertion of the new child into GLC might result in its growing
            if (auto glc = dynamic_cast<CEGUI::GridLayoutContainer*>(newParentManipulator->getWidget()))
            {
                if (glc->isAutoGrowing())
                    newParentManipulator->updatePropertiesFromWidget({"GridWidth", "GridHeight"});
            }
        }

        const size_t currIndex = widgetManipulator->getWidgetIndexInParent();
        const size_t targetIndex = (oldParentManipulator == newParentManipulator && currIndex < rec.newChildIndex)
                ? (rec.newChildIndex - 1) : rec.newChildIndex;
        CEGUIUtils::moveChildToIndex(widgetManipulator->getWidget(), targetIndex);

        // Update widget and its previous parent (the second is mostly for the layout container case)
        widgetManipulator->updateFromWidget(true, true);
        if (oldParentManipulator) oldParentManipulator->updateFromWidget(true, true);
    }

    _visualMode.getHierarchyDockWidget()->refresh();

    QUndoCommand::redo();
}

//---------------------------------------------------------------------

LayoutPasteCommand::LayoutPasteCommand(LayoutVisualMode& visualMode,
                                       const QString& targetPath,
                                       QByteArray&& data)
    : _visualMode(visualMode)
    , _targetPath(targetPath)
    , _data(std::move(data))
{
}

void LayoutPasteCommand::undo()
{
    QUndoCommand::undo();

    for (const QString& path : _createdWidgets)
        _visualMode.getScene()->deleteWidgetByPath(path);

    _grids.restore(_visualMode);

    _visualMode.getScene()->updatePropertySet();

    _createdWidgets.clear();
}

void LayoutPasteCommand::redo()
{
    LayoutScene* scene = _visualMode.getScene();
    LayoutManipulator* target = nullptr;
    if (!_targetPath.isEmpty())
    {
        target = findManipulator(_visualMode, _targetPath);
        if (!target)
        {
            QUndoCommand::redo();
            return;
        }
    }
    _grids.save(_visualMode, _targetPath);

    scene->clearSelection();

    QDataStream stream(&_data, QIODevice::ReadOnly);
    while (!stream.atEnd())
    {
        if (!target && !_createdWidgets.empty())
        {
            break; // Only one hierarchy can be the root widget
        }

        if (auto manipulator = CreateManipulatorFromDataStream(_visualMode, target, stream))
            _createdWidgets.push_back(manipulator->getWidgetPath());
    }

    // Update the topmost parent widget recursively to get possible resize or
    // repositions of the pasted widgets into the manipulator data.
    if (target) target->updateFromWidget(true, true);

    _visualMode.getHierarchyDockWidget()->refresh();

    if (_createdWidgets.size() == 1)
        setText(QString("Paste '%1' hierarchy to '%2'").arg(_createdWidgets[0]).arg(_targetPath));
    else
        setText(QString("Paste %1 hierarchies to '%2'").arg(_createdWidgets.size()).arg(_targetPath));

    QUndoCommand::redo();
}

//---------------------------------------------------------------------

LayoutDuplicateCommand::LayoutDuplicateCommand(LayoutVisualMode& visualMode, std::vector<Record>&& records)
    : _visualMode(visualMode)
    , _records(std::move(records))
{
    // Sort by child index descending to keep correct ordering of created widgets
    std::sort(_records.begin(), _records.end(), [](const Record& a, const Record& b)
    {
        return a.childIndex > b.childIndex;
    });

    if (_records.size() == 1)
        setText(QString("Duplicate '%1'").arg(_records[0].name));
    else
        setText(QString("Duplicate %1 widgets").arg(_records.size()));
}

void LayoutDuplicateCommand::undo()
{
    QUndoCommand::undo();

    for (const QString& path : _createdWidgets)
        _visualMode.getScene()->deleteWidgetByPath(path);

    _grids.restore(_visualMode);

    _visualMode.getScene()->updatePropertySet();

    _createdWidgets.clear();
}

void LayoutDuplicateCommand::redo()
{
    _visualMode.getScene()->clearSelection();

    for (auto& rec : _records)
    {
        auto parentManipulator = findManipulator(_visualMode, rec.parentPath);
        if (!parentManipulator) continue;
        _grids.save(_visualMode, rec.parentPath);

        QDataStream stream(&rec.data, QIODevice::ReadOnly);
        if (auto manipulator = CreateManipulatorFromDataStream(_visualMode, parentManipulator, stream, rec.childIndex + 1))
        {
            _createdWidgets.push_back(manipulator->getWidgetPath());
            parentManipulator->updateFromWidget(true, true);
        }
    }

    _visualMode.getHierarchyDockWidget()->refresh();

    QUndoCommand::redo();
}

//---------------------------------------------------------------------

LayoutRenameCommand::LayoutRenameCommand(LayoutVisualMode& visualMode, const QString& path, const QString& newName)
    : _visualMode(visualMode)
    , _newName(newName)
{
    int sepPos = path.lastIndexOf('/');
    if (sepPos < 0)
    {
        _oldName = path;
    }
    else
    {
        _oldName = path.mid(sepPos + 1);
        _parentPath = path.left(sepPos);
    }

    setText(QString("Rename '%1' to '%2'").arg(_oldName, _newName));
}

void LayoutRenameCommand::undo()
{
    QUndoCommand::undo();

    const QString fullPath = _parentPath.isEmpty() ? _newName : _parentPath + '/' + _newName;
    auto manipulator = findManipulator(_visualMode, fullPath);
    if (!manipulator) return;
    manipulator->getWidget()->setName(CEGUIUtils::qStringToString(_oldName));
    manipulator->updatePropertiesFromWidget({"Name"});
}

void LayoutRenameCommand::redo()
{
    const QString fullPath = _parentPath.isEmpty() ? _oldName : _parentPath + '/' + _oldName;
    auto manipulator = findManipulator(_visualMode, fullPath);
    if (manipulator)
    {
        manipulator->getWidget()->setName(CEGUIUtils::qStringToString(_newName));
        manipulator->updatePropertiesFromWidget({"Name"});
    }

    QUndoCommand::redo();
}

//---------------------------------------------------------------------

MoveInParentWidgetListCommand::MoveInParentWidgetListCommand(LayoutVisualMode& visualMode, QStringList&& paths, int delta)
    : _visualMode(visualMode)
    , _paths(std::move(paths))
    , _delta(delta)
{
    refreshText();
}

void MoveInParentWidgetListCommand::moveWidget(const QString& path, int step)
{
    auto manipulator = findManipulator(_visualMode, path);
    if (!manipulator) return;
    auto parentManipulator = static_cast<LayoutManipulator*>(manipulator->parentItem());
    auto widget = manipulator->getWidget();

    if (auto sibling = CEGUIUtils::getSiblingToSwap(*widget, step))
        widget->getParent()->swapChildren(widget, sibling);

    parentManipulator->updateFromWidget(true, true);
    parentManipulator->getTreeItem()->refreshOrderingData();
}

void MoveInParentWidgetListCommand::undo()
{
    QUndoCommand::undo();

    for (int i = 0; i < std::abs(_delta); ++i)
        for (auto it = _paths.crbegin(); it != _paths.crend(); ++it)
            moveWidget(*it, _delta > 0 ? -1 : 1);
}

void MoveInParentWidgetListCommand::redo()
{
    for (int i = 0; i < std::abs(_delta); ++i)
        for (const QString& path : _paths)
            moveWidget(path, _delta > 0 ? 1 : -1);

    QUndoCommand::redo();
}

bool MoveInParentWidgetListCommand::mergeWith(const QUndoCommand* other)
{
    const MoveInParentWidgetListCommand* otherCmd = dynamic_cast<const MoveInParentWidgetListCommand*>(other);
    if (!otherCmd) return false;

    const bool sameSet = std::is_permutation(_paths.cbegin(), _paths.cend(), otherCmd->_paths.cbegin(), otherCmd->_paths.cend());
    // The order of paths depends on the direction
    if (!sameSet || (_delta > 0) != (otherCmd->_delta > 0)) return false;

    _delta += otherCmd->_delta;
    refreshText();
    return true;
}

void MoveInParentWidgetListCommand::refreshText()
{
    if (_paths.size() == 1)
        setText(QString("Move '%1' by %2 in parent widget list").arg(_paths[0]).arg(_delta));
    else
        setText(QString("Move %1 widgets by %2 in parent widget list").arg(_paths.size()).arg(_delta));
}

//---------------------------------------------------------------------
