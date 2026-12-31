#include "src/ui/layout/LayoutCodePreview.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/ui/XMLSyntaxHighlighter.h"
#include "src/editors/layout/LayoutEditor.h"
#include "src/editors/layout/LayoutVisualMode.h"
#include "src/cegui/CEGUIUtils.h"
#include <CEGUI/WindowManager.h>
#include <qscrollbar.h>
#include <qundostack.h>
#include <qxmlstream.h>
#include <set>

LayoutCodePreview::LayoutCodePreview(LayoutVisualMode& visualMode)
    : _visualMode(visualMode)
{
    setReadOnly(true);
    setLineWrapMode(NoWrap);
    setFrameShape(NoFrame);

    QFont font("Courier New", 10);
    font.setStyleHint(QFont::Monospace);
    setFont(font);
    new XMLSyntaxHighlighter(document());

    _refreshTimer.setSingleShot(true);
    _refreshTimer.setInterval(150);
    connect(&_refreshTimer, &QTimer::timeout, this, &LayoutCodePreview::refresh);
    connect(visualMode.getEditor().getUndoStack(), &QUndoStack::indexChanged, this, &LayoutCodePreview::refreshLater);
    connect(visualMode.getScene(), &QGraphicsScene::selectionChanged, this, &LayoutCodePreview::refreshLater);
}

void LayoutCodePreview::refreshLater()
{
    if (isVisible()) _refreshTimer.start();
}

void LayoutCodePreview::showEvent(QShowEvent* event)
{
    QPlainTextEdit::showEvent(event);
    _refreshTimer.start();
}

void LayoutCodePreview::refresh()
{
    const CEGUI::Window* root = _visualMode.getRootWidget();
    const QString code = root ? CEGUIUtils::stringToQString(CEGUI::WindowManager::getSingleton().getLayoutAsString(*root)) : QString();
    if (code != toPlainText())
    {
        const int scrollPos = verticalScrollBar()->value();
        setPlainText(code);
        verticalScrollBar()->setValue(scrollPos);
    }

    showSelectedWidget();
}

void LayoutCodePreview::showSelectedWidget()
{
    std::set<LayoutManipulator*> selectedWidgets;
    _visualMode.getScene()->collectSelectedWidgets(selectedWidgets);
    std::set<QString> selectedPaths;
    for (const LayoutManipulator* manipulator : selectedWidgets)
        selectedPaths.insert(manipulator->getWidgetPath());

    QList<QTextEdit::ExtraSelection> selections;
    if (!selectedPaths.empty())
    {
        QTextEdit::ExtraSelection selection;
        QColor colour = palette().color(QPalette::Highlight);
        colour.setAlpha(60);
        selection.format.setBackground(colour);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);

        // Names are only unique inside a parent, so compare whole paths
        const QString code = toPlainText();
        QXmlStreamReader reader(code);
        QStringList path;
        while (!reader.atEnd())
        {
            const auto token = reader.readNext();
            const bool isWindow = (reader.name() == u"Window");
            const bool isAutoWindow = (reader.name() == u"AutoWindow");
            if (!isWindow && !isAutoWindow) continue;

            if (token == QXmlStreamReader::StartElement)
            {
                path.append(reader.attributes().value(isWindow ? "name" : "namePath").toString());
                if (selectedPaths.count(path.join('/')))
                {
                    const auto tagStart = code.lastIndexOf('<', std::max<qint64>(0, reader.characterOffset() - 1));
                    selection.cursor = QTextCursor(document()->findBlock(static_cast<int>(std::max<qsizetype>(0, tagStart))));
                    selections.append(selection);
                }
            }
            else if (token == QXmlStreamReader::EndElement && !path.empty())
                path.removeLast();
        }
    }
    setExtraSelections(selections);

    if (!selections.empty())
    {
        setTextCursor(selections.front().cursor);
        centerCursor();
    }
}
