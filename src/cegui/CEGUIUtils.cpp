#include "src/cegui/CEGUIUtils.h"
#include "src/cegui/CEGUIManager.h" //!!!for OpenGL context! TODO: encapsulate?
#include <CEGUI/widgets/GridLayoutContainer.h>
#include <CEGUI/widgets/ItemEntry.h>
#include <CEGUI/widgets/ItemListBase.h>
#include <CEGUI/CoordConverter.h>
#include <CEGUI/ColourRect.h>
#include <CEGUI/WindowManager.h>
#include <CEGUI/widgets/TabControl.h>
#include <CEGUI/widgets/ButtonBase.h>
#include <qdatastream.h>
#include <qiodevice.h>

namespace CEGUIUtils
{

QString stringToQString(const CEGUI::String& str)
{
#if (CEGUI_STRING_CLASS == CEGUI_STRING_CLASS_UTF_8 || CEGUI_STRING_CLASS == CEGUI_STRING_CLASS_ASCII)
    return QString(str.c_str());
#elif (CEGUI_STRING_CLASS == CEGUI_STRING_CLASS_UTF_32)
    return QString(CEGUI::String::convertUtf32ToUtf8(str.c_str()).c_str());
#else
    #error "Unknown CEGUI::String implementation, consider adding support for it!"
#endif
}

CEGUI::String qStringToString(const QString& str)
{
    return CEGUI::String(str.toUtf8().data());
}

// Returns a valid CEGUI widget name out of the supplied name, if possible. Returns empty string if
// the supplied name is invalid and can't be converted to a valid name (an empty string for example).
QString getValidWidgetName(const QString& name)
{
    QString result = name.trimmed();
    for (QChar& ch : result)
    {
        if (ch == '/' || ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            ch = '_';
    }
    return result;
}

QString getUniqueChildWidgetName(const CEGUI::Window& parent, const QString& baseName)
{
    return stringToQString(getUniqueChildWidgetName(parent, qStringToString(baseName)));
}

// Finds a unique name for a child widget of the manipulated widget.
// The resulting name's format is the base with a number appended.
CEGUI::String getUniqueChildWidgetName(const CEGUI::Window& parent, const CEGUI::String& baseName)
{
    CEGUI::String candidate = baseName;
    int i = 2;
    while (parent.isChild(candidate))
    {
        candidate = baseName + std::to_string(i);
        ++i;
    }

    return candidate;
}

QString getRelativePath(const CEGUI::Window* widget, const CEGUI::Window* parent)
{
    if (!widget || widget == parent) return QString{};

    QString name = stringToQString(widget->getName());
    auto w = widget->getParent();
    while (w && w != parent)
    {
        name = stringToQString(w->getName()) + "/" + name;
        w = w->getParent();
    }

    return name;
}

void removeNestedPaths(QStringList& paths)
{
    paths.erase(std::remove_if(paths.begin(), paths.end(), [&](const QString& path)
    {
        for (const QString& potentialParentPath : paths)
            if (path.startsWith(potentialParentPath + '/'))
                return true;

        return false;
    }), paths.end());
}

bool serializeWidget(const CEGUI::Window& widget, QDataStream& stream, bool recursive)
{
    if (!stream.device()->isWritable()) return false;

    stream << stringToQString(widget.getName());
    stream << stringToQString(widget.getType());
    stream << widget.isAutoWindow();

    const auto propertyCounterPosition = stream.device()->pos();

    uint16_t propertyCount = 0;
    stream << propertyCount;

    auto it = widget.getPropertyIterator();
    while (!it.isAtEnd())
    {
        const auto& propertyName = it.getCurrentKey();
        ++it;

        if (widget.isPropertyBannedFromXML(propertyName)) continue;

        // FIXME IN CEGUI: LookNFeel can override property value, and if we don't save it we can lose it.
        // E.g. auto-surface is false by default but TaharezLook/FrameWindow sets it to true. So if we
        // don't save 'false' because it is default we will get 'true' from LnF after deserialization.
        //if (widget.isPropertyDefault(propertyName)) continue;

        const auto propertyValue = widget.getProperty(propertyName);

        // It is OK to have no renderer but not to set the empty name. Strange.
        if (propertyName == "WindowRenderer" && propertyValue.empty()) continue;

        stream << stringToQString(propertyName);
        stream << stringToQString(propertyValue);
        ++propertyCount;
    }

    auto currPosition = stream.device()->pos();
    stream.device()->seek(propertyCounterPosition);
    stream << propertyCount;
    stream.device()->seek(currPosition);

    if (!recursive)
    {
        stream << static_cast<uint16_t>(0); // Child count
        return true;
    }

    assert(widget.getChildCount() <= std::numeric_limits<uint16_t>().max());

    const auto childCounterPosition = stream.device()->pos();

    uint16_t childCount = 0;
    stream << childCount;

    // Some widget types require special processing due to overridden writeChildWindowsXML().
    // TODO: move to CEGUI side, implement universal format-agnostic (de)serialization there!
    auto tabCtl = dynamic_cast<const CEGUI::TabControl*>(&widget);
    const bool isGrid = dynamic_cast<const CEGUI::GridLayoutContainer*>(&widget) != nullptr;

    // First serialize normal children. Empty grid cells are auto-windows and should keep their place.
    for (size_t i = 0; i < widget.getChildCount(); ++i)
    {
        const CEGUI::Window* child = widget.getChildAtIndex(i);
        assert(child);
        if (child->isAutoWindow() && !isGrid) continue;
        serializeWidget(*child, stream, true);
        ++childCount;
    }

    // Then serialize auto-windows. Some of them may depend on normal children, e.g. TabControl buttons.
    for (size_t i = 0; i < widget.getChildCount(); ++i)
    {
        const CEGUI::Window* child = widget.getChildAtIndex(i);
        assert(child);
        if (!child->isAutoWindow() || isGrid) continue;

        if (tabCtl && child->getName() == CEGUI::TabControl::ContentPaneName)
        {
            // Save tabs as direct children of the TabControl
            const size_t tabCount = tabCtl->getTabCount();
            assert(widget.getChildCount() + tabCount - 1 <= std::numeric_limits<uint16_t>().max());
            for (size_t j = 0; j < tabCount; ++j)
                serializeWidget(*tabCtl->getTabContentsAtIndex(j), stream, true);
            childCount += static_cast<uint16_t>(tabCount);
        }
        else if (tabCtl && child->getName() == CEGUI::TabControl::TabButtonPaneName)
        {
            // Skip
        }
        else
        {
            serializeWidget(*child, stream, true);
            ++childCount;
        }
    }

    currPosition = stream.device()->pos();
    stream.device()->seek(childCounterPosition);
    stream << childCount;
    stream.device()->seek(currPosition);

    return true;
}

CEGUI::Window* deserializeWidget(QDataStream& stream, CEGUI::Window* parent, size_t index)
{
    QString name, type;
    stream >> name;
    stream >> type;

    bool isAutoWidget = false;
    stream >> isAutoWidget;

    CEGUI::Window* widget = nullptr;

    // GridLayoutContainer creates its own empty cells with generated names so only skip their stream data
    const bool isEmptyGridCell = isAutoWidget && dynamic_cast<CEGUI::GridLayoutContainer*>(parent);

    if (!isEmptyGridCell)
    {
        if (isAutoWidget)
        {
            if (!parent)
            {
                assert(false && "Root widget can't be an auto widget!");
                return nullptr;
            }
            else
            {
                widget = parent->getChild(qStringToString(name));
                if (!widget || widget->getType() != qStringToString(type))
                {
                    assert(false && "Skipping widget construction because it's an auto widget, the types don't match though!");
                    return nullptr;
                }
            }
        }
        else
        {
            CEGUI::String widgetName = qStringToString(name);
            if (parent) widgetName = getUniqueChildWidgetName(*parent, widgetName);
            widget = CEGUI::WindowManager::getSingleton().createWindow(qStringToString(type), widgetName);
            if (parent && !insertChild(parent, widget, index))
            {
                CEGUI::WindowManager::getSingleton().destroyWindow(widget);
                return nullptr;
            }
        }
    }

    uint16_t propertyCount = 0;
    stream >> propertyCount;
    for (uint16_t i = 0; i < propertyCount; ++i)
    {
        QString propertyName, propertyValue;
        stream >> propertyName;
        stream >> propertyValue;
        if (!isEmptyGridCell) setWidgetProperty(widget, qStringToString(propertyName), qStringToString(propertyValue));
    }

    uint16_t childCount = 0;
    stream >> childCount;
    const bool isGrid = dynamic_cast<CEGUI::GridLayoutContainer*>(widget) != nullptr;
    for (uint16_t i = 0; i < childCount; ++i)
    {
        if (isGrid)
            deserializeWidget(stream, widget, i);
        else
            deserializeWidget(stream, widget);
    }

    return widget;
}

void setupNewChild(CEGUI::Window& parent, CEGUI::Window& widget)
{
    if (widget.getText().empty())
    {
        if (dynamic_cast<CEGUI::TabControl*>(&parent))
            widget.setText("New tab");
        else if (dynamic_cast<CEGUI::ButtonBase*>(&widget) && !widget.isAutoWindow())
            widget.setText(widget.getName());
    }
}

size_t minNormalChildIndex(const CEGUI::Window& parent)
{
    if (dynamic_cast<const CEGUI::GridLayoutContainer*>(&parent)) return 0;
    size_t firstNormal = 0;
    for (size_t i = 0; i < parent.getChildCount(); ++i)
        if (parent.getChildAtIndex(i)->isAutoWindow())
            firstNormal = i + 1;
    return firstNormal;
}

static void moveTabToIndex(CEGUI::TabControl& tabCtl, CEGUI::Window* tab, size_t targetIndex)
{
    const size_t count = tabCtl.getTabCount();
    if (count < 2) return;
    targetIndex = std::min(targetIndex, count - 1);

    std::vector<CEGUI::Window*> order;
    order.reserve(count);
    CEGUI::Window* selected = tabCtl.getTabContentsAtIndex(tabCtl.getSelectedTabIndex());
    for (size_t i = 0; i < count; ++i)
        if (auto w = tabCtl.getTabContentsAtIndex(i); w != tab)
            order.push_back(w);
    order.insert(order.begin() + static_cast<ptrdiff_t>(targetIndex), tab);

    bool same = true;
    for (size_t i = 0; i < count; ++i)
        if (tabCtl.getTabContentsAtIndex(i) != order[i]) { same = false; break; }
    if (same) return;

    // TabControl has no tab reorder API so re-adding restores both button and content order
    for (auto w : order) tabCtl.removeTab(w->getName());
    for (auto w : order) tabCtl.addTab(w);
    if (selected) tabCtl.setSelectedTab(selected->getName());
}

void moveChildToIndex(CEGUI::Window* widget, size_t targetIndex)
{
    auto realParent = widget ? widget->getParent() : nullptr;
    if (!realParent) return;

    if (auto tabCtl = dynamic_cast<CEGUI::TabControl*>(realParent->getParent());
        tabCtl && realParent->getName() == CEGUI::TabControl::ContentPaneName)
    {
        moveTabToIndex(*tabCtl, widget, targetIndex);
        return;
    }

    if (!widget->isAutoWindow())
        targetIndex = std::max(targetIndex, minNormalChildIndex(*realParent));

    const size_t count = realParent->getChildCount();
    if (count < 2) return;
    targetIndex = std::min(targetIndex, count - 1);

    const size_t currIndex = realParent->getChildIndex(widget);
    if (currIndex != targetIndex)
    {
        const size_t destIndex = (targetIndex > currIndex) ? (targetIndex + 1) : targetIndex;
        realParent->moveChildToIndex(currIndex, destIndex);
    }

    // ItemListBase lays out ItemEntry children from its separate list rather than Element::d_children
    if (auto ilb = dynamic_cast<CEGUI::ItemListBase*>(realParent); ilb && !ilb->isSortEnabled())
    {
        if (auto entry = dynamic_cast<CEGUI::ItemEntry*>(widget))
        {
            const CEGUI::ItemEntry* nextEntry = nullptr;
            const size_t itemPos = realParent->getChildIndex(widget);
            for (size_t i = itemPos + 1; i < realParent->getChildCount(); ++i)
            {
                if (auto e = dynamic_cast<CEGUI::ItemEntry*>(realParent->getChildAtIndex(i)))
                {
                    nextEntry = e;
                    break;
                }
            }
            const size_t desiredListPos = nextEntry ? ilb->getItemIndex(nextEntry) : ilb->getItemCount();
            const size_t currentListPos = ilb->getItemIndex(entry);
            if (currentListPos != desiredListPos && currentListPos + 1 != desiredListPos)
            {
                realParent->removeChild(entry);
                if (nextEntry)
                    ilb->insertItem(entry, nextEntry);
                else
                    ilb->addItem(entry);
                const size_t newCurr = realParent->getChildIndex(widget);
                if (newCurr != itemPos)
                {
                    const size_t dest = (itemPos > newCurr) ? (itemPos + 1) : itemPos;
                    realParent->moveChildToIndex(newCurr, dest);
                }
            }
        }
    }
}

void addChild(CEGUI::Window* parent, CEGUI::Window* widget)
{
    if (!parent || !widget) return;

    // Activate CEGUI OpenGL context for possible imagery cache FBO manipulations
    CEGUIManager::Instance().makeOpenGLContextCurrent();
    parent->addChild(widget);
    CEGUIManager::Instance().doneOpenGLContextCurrent();
}

bool insertChild(CEGUI::Window* parent, CEGUI::Window* widget, size_t index)
{
    if (!parent || !widget) return false;

    // Check grid layout capacity limitation
    if (auto glc = dynamic_cast<CEGUI::GridLayoutContainer*>(parent))
    {
        if (!glc->isAutoGrowing())
        {
            const size_t capacity = glc->getGridWidth() * glc->getGridHeight();
            if (capacity <= glc->getActualChildCount())
                return false;
        }
    }

    // Activate CEGUI OpenGL context for possible imagery cache FBO manipulations
    CEGUIManager::Instance().makeOpenGLContextCurrent();
    if (dynamic_cast<CEGUI::GridLayoutContainer*>(parent))
    {
        if (index < parent->getChildCount())
            parent->addChildAtIndex(widget, index);
        else
            parent->addChild(widget);
    }
    else
    {
        parent->addChild(widget);
        if (index != std::numeric_limits<size_t>().max())
            moveChildToIndex(widget, index);
    }
    CEGUIManager::Instance().doneOpenGLContextCurrent();

    return true;
}

// Returns the next widget in the parent list while skipping internal widgets except empty grid cells
CEGUI::Window* getSiblingToSwap(const CEGUI::Window& widget, int step)
{
    auto parent = widget.getParent();
    if (!parent || widget.isAutoWindow()) return nullptr;

    const bool isGrid = dynamic_cast<CEGUI::GridLayoutContainer*>(parent) != nullptr;
    const int count = static_cast<int>(parent->getChildCount());
    for (int i = static_cast<int>(parent->getChildIndex(&widget)) + step; i >= 0 && i < count; i += step)
    {
        auto sibling = parent->getChildAtIndex(i);
        if (isGrid || !sibling->isAutoWindow()) return sibling;
    }

    return nullptr;
}

void removeChild(CEGUI::Window* widget)
{
    if (!widget) return;

    if (auto parent = widget->getParent())
    {
        // Activate CEGUI OpenGL context for possible imagery cache FBO manipulations
        CEGUIManager::Instance().makeOpenGLContextCurrent();
        if (auto tabCtl = dynamic_cast<CEGUI::TabControl*>(parent->getParent()))
            tabCtl->removeTab(widget->getName());
        else
            parent->removeChild(widget);
        CEGUIManager::Instance().doneOpenGLContextCurrent();
    }
}

void setWidgetProperty(CEGUI::Window* widget, const CEGUI::String& name, const CEGUI::String& value)
{
    if (!widget) return;

    // Some properties require CEGUI OpenGL context to be active when being changed
    const bool oglContextDependent =
            // Imagery cache texture size may need to be changed
            (widget->isUsingAutoRenderingSurface() &&
                ((name == "Area") ||
                 (name == "Size") ||
                 (name == "MinSize") ||
                 (name == "MaxSize") ||
                 (name == "AdjustWidthToContent") ||
                 (name == "AdjustHeightToContent") ||
                 (name == "AspectRatio") ||
                 (name == "AspectMode"))) ||
            // Directly dependent on OpenGL
            (name == "AutoRenderingSurface") ||
            (name == "AutoRenderingSurfaceStencilEnabled");
    if (oglContextDependent) CEGUIManager::Instance().makeOpenGLContextCurrent();

    widget->setProperty(name, value);

    if (oglContextDependent) CEGUIManager::Instance().doneOpenGLContextCurrent();
}

void setWidgetArea(CEGUI::Window* widget, const CEGUI::UVector2& pos, const CEGUI::USize& size)
{
    if (!widget) return;
    if (widget->isUsingAutoRenderingSurface()) CEGUIManager::Instance().makeOpenGLContextCurrent();

    widget->setArea(pos, size);

    if (widget->isUsingAutoRenderingSurface()) CEGUIManager::Instance().doneOpenGLContextCurrent();
}

CEGUI::MouseButton qtMouseButtonToMouseButton(Qt::MouseButton button)
{
    switch (button)
    {
        case Qt::RightButton: return CEGUI::MouseButton::Right;
        case Qt::MiddleButton: return CEGUI::MouseButton::Middle;
        case Qt::XButton1: return CEGUI::MouseButton::X1;
        case Qt::XButton2: return CEGUI::MouseButton::X2;
        default: return CEGUI::MouseButton::Left;
    }
}

// Shame this isn't standardised :-/ Was a pain to write down.
// And to port too...
CEGUI::Key::Scan qtKeyToKey(int key, bool numpad)
{
    // TODO: re-check sometimes!
    // CEGUI keys not supported by Qt:
    //    RightWindows    =0xDC,  /* Right Windows key - Correct spelling :) */
    //    RightShift      =0x36,
    //    Stop            =0x95,  /*(NEC PC98) */ - conflicts with WebStop now
    //    RightControl    =0x9D,
    //    Oem102          =0x56,  /* < > | on UK/Germany keyboards */
    //    Kana            =0x70,  /* (Japanese keyboard)            */
    //    AbntC1          =0x73,  /* / ? on Portugese (Brazilian) keyboards */
    //    Convert         =0x79,  /* (Japanese keyboard)            */
    //    NoConvert       =0x7B,  /* (Japanese keyboard)            */
    //    AbntC2          =0x7E,  /* Numpad . on Portugese (Brazilian) keyboards */
    //    Ax              =0x96,  /*                     (Japan AX) */
    //    Unlabeled       =0x97,  /*                        (J3100) */

    switch (key)
    {
        case Qt::Key_Escape: return CEGUI::Key::Scan::Esc;
        case Qt::Key_Tab: return CEGUI::Key::Scan::Tab;
        case Qt::Key_Backspace: return CEGUI::Key::Scan::Backspace;
        case Qt::Key_Return:
        case Qt::Key_Enter: return numpad ? CEGUI::Key::Scan::NumpadEnter : CEGUI::Key::Scan::Return;
        case Qt::Key_Insert: return CEGUI::Key::Scan::Insert;
        case Qt::Key_Delete: return CEGUI::Key::Scan::DeleteKey;
        case Qt::Key_Pause: return CEGUI::Key::Scan::Pause;
        case Qt::Key_SysReq: return CEGUI::Key::Scan::SysRq;
        case Qt::Key_Home: return CEGUI::Key::Scan::Home;
        case Qt::Key_End: return CEGUI::Key::Scan::End;
        case Qt::Key_Left: return CEGUI::Key::Scan::ArrowLeft;
        case Qt::Key_Up: return CEGUI::Key::Scan::ArrowUp;
        case Qt::Key_Right: return CEGUI::Key::Scan::ArrowRight;
        case Qt::Key_Down: return CEGUI::Key::Scan::ArrowDown;
        case Qt::Key_PageUp: return CEGUI::Key::Scan::PageUp;
        case Qt::Key_PageDown: return CEGUI::Key::Scan::PageDown;
        case Qt::Key_Shift: return CEGUI::Key::Scan::LeftShift;
        case Qt::Key_Control: return CEGUI::Key::Scan::LeftControl;
        case Qt::Key_Meta: return CEGUI::Key::Scan::LeftWindows;
        case Qt::Key_Alt: return CEGUI::Key::Scan::LeftAlt;
        case Qt::Key_F1: return CEGUI::Key::Scan::F1;
        case Qt::Key_F2: return CEGUI::Key::Scan::F2;
        case Qt::Key_F3: return CEGUI::Key::Scan::F3;
        case Qt::Key_F4: return CEGUI::Key::Scan::F4;
        case Qt::Key_F5: return CEGUI::Key::Scan::F5;
        case Qt::Key_F6: return CEGUI::Key::Scan::F6;
        case Qt::Key_F7: return CEGUI::Key::Scan::F7;
        case Qt::Key_F8: return CEGUI::Key::Scan::F8;
        case Qt::Key_F9: return CEGUI::Key::Scan::F9;
        case Qt::Key_F10: return CEGUI::Key::Scan::F10;
        case Qt::Key_F11: return CEGUI::Key::Scan::F11;
        case Qt::Key_F12: return CEGUI::Key::Scan::F12;
        case Qt::Key_F13: return CEGUI::Key::Scan::F13;
        case Qt::Key_F14: return CEGUI::Key::Scan::F14;
        case Qt::Key_F15: return CEGUI::Key::Scan::F15;
        case Qt::Key_Space: return CEGUI::Key::Scan::Space;
        case Qt::Key_Apostrophe: return CEGUI::Key::Scan::Apostrophe;
        case Qt::Key_Comma: return numpad ? CEGUI::Key::Scan::NumpadComma : CEGUI::Key::Scan::Comma;
        case Qt::Key_Asterisk:
        case Qt::Key_multiply: return CEGUI::Key::Scan::Multiply; // 'Multiply' is a numpad '*' but we don't check flag, no other '+' exists
        case Qt::Key_Plus: return CEGUI::Key::Scan::Add; // 'Add' is a numpad '+' but we don't check flag, no other '+' exists
        case Qt::Key_Minus: return numpad ? CEGUI::Key::Scan::Subtract : CEGUI::Key::Scan::Minus;
        case Qt::Key_Period: return numpad ? CEGUI::Key::Scan::Decimal : CEGUI::Key::Scan::Period;
        case Qt::Key_Slash: return numpad ? CEGUI::Key::Scan::Divide : CEGUI::Key::Scan::ForwardSlash;
        case Qt::Key_Backslash: return CEGUI::Key::Scan::Backslash;
        case Qt::Key_0: return numpad ? CEGUI::Key::Scan::Numpad_0 : CEGUI::Key::Scan::Zero;
        case Qt::Key_1: return numpad ? CEGUI::Key::Scan::Numpad_1 : CEGUI::Key::Scan::One;
        case Qt::Key_2: return numpad ? CEGUI::Key::Scan::Numpad_2 : CEGUI::Key::Scan::Two;
        case Qt::Key_3: return numpad ? CEGUI::Key::Scan::Numpad_3 : CEGUI::Key::Scan::Three;
        case Qt::Key_4: return numpad ? CEGUI::Key::Scan::Numpad_4 : CEGUI::Key::Scan::Four;
        case Qt::Key_5: return numpad ? CEGUI::Key::Scan::Numpad_5 : CEGUI::Key::Scan::Five;
        case Qt::Key_6: return numpad ? CEGUI::Key::Scan::Numpad_6 : CEGUI::Key::Scan::Six;
        case Qt::Key_7: return numpad ? CEGUI::Key::Scan::Numpad_7 : CEGUI::Key::Scan::Seven;
        case Qt::Key_8: return numpad ? CEGUI::Key::Scan::Numpad_8 : CEGUI::Key::Scan::Eight;
        case Qt::Key_9: return numpad ? CEGUI::Key::Scan::Numpad_9 : CEGUI::Key::Scan::Nine;
        case Qt::Key_Colon: return CEGUI::Key::Scan::Colon;
        case Qt::Key_Semicolon: return CEGUI::Key::Scan::Semicolon;
        case Qt::Key_Equal: return numpad ? CEGUI::Key::Scan::NumpadEquals : CEGUI::Key::Scan::Equals;
        case Qt::Key_At: return CEGUI::Key::Scan::At;
        case Qt::Key_A: return CEGUI::Key::Scan::A;
        case Qt::Key_B: return CEGUI::Key::Scan::B;
        case Qt::Key_C: return CEGUI::Key::Scan::C;
        case Qt::Key_D: return CEGUI::Key::Scan::D;
        case Qt::Key_E: return CEGUI::Key::Scan::E;
        case Qt::Key_F: return CEGUI::Key::Scan::F;
        case Qt::Key_G: return CEGUI::Key::Scan::G;
        case Qt::Key_H: return CEGUI::Key::Scan::H;
        case Qt::Key_I: return CEGUI::Key::Scan::I;
        case Qt::Key_J: return CEGUI::Key::Scan::J;
        case Qt::Key_K: return CEGUI::Key::Scan::K;
        case Qt::Key_L: return CEGUI::Key::Scan::L;
        case Qt::Key_M: return CEGUI::Key::Scan::M;
        case Qt::Key_N: return CEGUI::Key::Scan::N;
        case Qt::Key_O: return CEGUI::Key::Scan::O;
        case Qt::Key_P: return CEGUI::Key::Scan::P;
        case Qt::Key_Q: return CEGUI::Key::Scan::Q;
        case Qt::Key_R: return CEGUI::Key::Scan::R;
        case Qt::Key_S: return CEGUI::Key::Scan::S;
        case Qt::Key_T: return CEGUI::Key::Scan::T;
        case Qt::Key_U: return CEGUI::Key::Scan::U;
        case Qt::Key_V: return CEGUI::Key::Scan::V;
        case Qt::Key_W: return CEGUI::Key::Scan::W;
        case Qt::Key_X: return CEGUI::Key::Scan::X;
        case Qt::Key_Y: return CEGUI::Key::Scan::Y;
        case Qt::Key_Z: return CEGUI::Key::Scan::Z;
        case Qt::Key_CapsLock: return CEGUI::Key::Scan::Capital;
        case Qt::Key_NumLock: return CEGUI::Key::Scan::NumLock;
        case Qt::Key_ScrollLock: return CEGUI::Key::Scan::ScrollLock;
        case Qt::Key_AltGr: return CEGUI::Key::Scan::RightAlt;
        case Qt::Key_Underscore: return CEGUI::Key::Scan::Underline;
        case Qt::Key_yen: return CEGUI::Key::Scan::Yen; // For Japanese keyboard
        case Qt::Key_Kanji: return CEGUI::Key::Scan::Kanji; // For Japanese keyboard
        case Qt::Key_Dead_Circumflex: return CEGUI::Key::Scan::PrevTrack; // For Japanese keyboard
        case Qt::Key_MediaTogglePlayPause: return CEGUI::Key::Scan::PlayPause;
        case Qt::Key_MediaPrevious: return CEGUI::Key::Scan::PrevTrack;
        case Qt::Key_MediaNext: return CEGUI::Key::Scan::NextTrack;
        case Qt::Key_MediaStop: return CEGUI::Key::Scan::MediaStop;
        case Qt::Key_VolumeUp: return CEGUI::Key::Scan::VolumeUp;
        case Qt::Key_VolumeDown: return CEGUI::Key::Scan::VolumeDown;
        case Qt::Key_VolumeMute: return CEGUI::Key::Scan::Mute;
        case Qt::Key_Select: return CEGUI::Key::Scan::MediaSelect;
        case Qt::Key_Favorites: return CEGUI::Key::Scan::WebFavorites;
        case Qt::Key_Search: return CEGUI::Key::Scan::WebSearch;
        case Qt::Key_Refresh: return CEGUI::Key::Scan::WebRefresh;
        case Qt::Key_Forward: return CEGUI::Key::Scan::WebForward;
        case Qt::Key_Back: return CEGUI::Key::Scan::WebBack;
        case Qt::Key_Stop: return CEGUI::Key::Scan::WebStop;
        case Qt::Key_HomePage: return CEGUI::Key::Scan::WebHome;
        //case Qt::Key_Stop: return CEGUI::Key::Scan::Stop; // NEC PC98
        case Qt::Key_PowerOff: return CEGUI::Key::Scan::Power;
        case Qt::Key_Sleep: return CEGUI::Key::Scan::Sleep;
        case Qt::Key_WakeUp: return CEGUI::Key::Scan::Wake;
        case Qt::Key_LaunchMail: return CEGUI::Key::Scan::Mail;
        case Qt::Key_Calculator: return CEGUI::Key::Scan::Calculator;
        case Qt::Key_Explorer: return CEGUI::Key::Scan::MyComputer; // OK for now
        case Qt::Key_ApplicationRight:
        case Qt::Key_ApplicationLeft: return CEGUI::Key::Scan::AppMenu;
        case Qt::Key_Dead_Grave: return CEGUI::Key::Scan::Grave;
        case Qt::Key_BracketLeft: return CEGUI::Key::Scan::LeftBracket;
        case Qt::Key_BracketRight: return CEGUI::Key::Scan::RightBracket;

        // The rest are weird keys I refuse to type here
        default: return CEGUI::Key::Scan::Unknown;
    }
}

}

QDataStream& operator <<(QDataStream& stream, const CEGUI::UDim& value)
{
    stream << value.d_scale;
    stream << value.d_offset;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::UDim& value)
{
    stream >> value.d_scale;
    stream >> value.d_offset;
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::UVector2& value)
{
    stream << value.d_x;
    stream << value.d_y;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::UVector2& value)
{
    stream >> value.d_x;
    stream >> value.d_y;
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::UVector3& value)
{
    stream << value.d_x;
    stream << value.d_y;
    stream << value.d_z;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::UVector3& value)
{
    stream >> value.d_x;
    stream >> value.d_y;
    stream >> value.d_z;
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::USize& value)
{
    stream << value.d_width;
    stream << value.d_height;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::USize& value)
{
    stream >> value.d_width;
    stream >> value.d_height;
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::URect& value)
{
    stream << value.d_min;
    stream << value.d_max;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::URect& value)
{
    stream >> value.d_min;
    stream >> value.d_max;
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::UBox& value)
{
    stream << value.d_top;
    stream << value.d_left;
    stream << value.d_right;
    stream << value.d_bottom;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::UBox& value)
{
    stream >> value.d_top;
    stream >> value.d_left;
    stream >> value.d_right;
    stream >> value.d_bottom;
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::Colour& value)
{
    stream << value.getRed();
    stream << value.getGreen();
    stream << value.getBlue();
    stream << value.getAlpha();
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::Colour& value)
{
    float r, g, b, a;
    stream >> r;
    stream >> g;
    stream >> b;
    stream >> a;
    value.set(r, g, b, a);
    return stream;
}

QDataStream& operator <<(QDataStream& stream, const CEGUI::ColourRect& value)
{
    stream << value.d_top_left;
    stream << value.d_top_right;
    stream << value.d_bottom_left;
    stream << value.d_bottom_right;
    return stream;
}

QDataStream& operator >>(QDataStream& stream, CEGUI::ColourRect& value)
{
    stream >> value.d_top_left;
    stream >> value.d_top_right;
    stream >> value.d_bottom_left;
    stream >> value.d_bottom_right;
    return stream;
}
