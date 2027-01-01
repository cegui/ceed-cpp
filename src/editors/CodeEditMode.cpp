#include "src/editors/CodeEditMode.h"
#include "qmessagebox.h"
#include "qscrollbar.h"
#include <qevent.h>
#include <algorithm>

CodeEditMode::CodeEditMode(MultiModeEditor& editor)
    : IEditMode(editor)
{
    document()->setUndoRedoEnabled(false);
    connect(document(), &QTextDocument::contentsChange, this, &CodeEditMode::slot_contentsChange);

    // TODO: unify with TextEditor?
    QFont font("Courier New", 10);
    font.setStyleHint(QFont::Monospace);
    document()->setDefaultFont(font);

    setTabStopDistance(4 * QFontMetrics(font).horizontalAdvance(' '));
}

void CodeEditMode::keyPressEvent(QKeyEvent* event)
{
    if (event == QKeySequence::Undo)
    {
        _editor.getUndoStack()->undo();
        event->accept();
        return;
    }
    else if (event == QKeySequence::Redo)
    {
        _editor.getUndoStack()->redo();
        event->accept();
        return;
    }

    QTextEdit::keyPressEvent(event);
}

void CodeEditMode::activate(MainWindow& /*mainWindow*/, bool editorActivated)
{
    //IEditMode::activate(mainWindow);

    // Update text only when first opened or when an editor mode is switched
    if (!editorActivated) refreshFromVisual();
}

bool CodeEditMode::deactivate(MainWindow& /*mainWindow*/, bool editorDeactivated)
{
    if (editorDeactivated) return true;

    bool ret = propagateToVisual();
    if (!ret)
    {
        // The file contains more than just CR LF
        auto result = QMessageBox::question(this,
                             "Parsing the Code changes failed!",
                             "Parsing of the changes done in Code edit mode failed, the result couldn't be accepted.\n"
                             "Press Cancel to stay in the Code edit mode to correct the mistake(s) or press Discard to "
                             "discard the changes and go back to the previous state (before you entered the code edit mode).",
                             QMessageBox::Cancel | QMessageBox::Discard,
                             QMessageBox::Cancel);

        if (result == QMessageBox::Cancel)
            ret = false; // We don't want to switch out of this widget
        else if (result == QMessageBox::Discard)
            ret = true; // The visual element wasn't touched (the error is thrown before that)
    }

    return ret; // && IEditMode::deactivate(mainWindow);
}

void CodeEditMode::refreshFromVisual()
{
    setCodeWithoutUndoHistory(getNativeCode());
}

// Propagates source code from this Code editing mode to your editor implementation.
// Returns true if changes were accepted (code if valid) & false otherwise.
bool CodeEditMode::propagateToVisual()
{
    auto source = document()->toPlainText();

    // For some reason, Qt calls hideEvent even though the tab widget was never shown :-/
    // in this case the source will be empty and parsing it will fail
    if (source.isEmpty()) return true;

    return propagateNativeCode(source);
}

void CodeEditMode::setCodeWithoutUndoHistory(const QString& code)
{
    ignoreUndoCommands = true;
    setPlainText(code);
    lastUndoText = document()->toPlainText();
    ignoreUndoCommands = false;
}

void CodeEditMode::applyPatchWithoutUndoHistory(int position, int removeCount, const QString& insertText)
{
    ignoreUndoCommands = true;
    QTextCursor cursor(document());
    cursor.setPosition(position);
    if (removeCount > 0)
        cursor.setPosition(position + removeCount, QTextCursor::KeepAnchor);
    cursor.insertText(insertText);
    setTextCursor(cursor);
    lastUndoText = document()->toPlainText();
    ignoreUndoCommands = false;
}

void CodeEditMode::slot_contentsChange(int /*position*/, int charsRemoved, int charsAdded)
{
    if (charsRemoved == 0 && charsAdded == 0) return;

    const QString newText = document()->toPlainText();
    if (!ignoreUndoCommands && newText != lastUndoText)
    {
        qsizetype prefix = 0;
        const qsizetype minLen = std::min(lastUndoText.size(), newText.size());
        while (prefix < minLen && lastUndoText[prefix] == newText[prefix])
            ++prefix;

        qsizetype suffix = 0;
        while (suffix < minLen - prefix &&
               lastUndoText[lastUndoText.size() - 1 - suffix] == newText[newText.size() - 1 - suffix])
            ++suffix;

        QString removed = lastUndoText.mid(prefix, lastUndoText.size() - prefix - suffix);
        QString added = newText.mid(prefix, newText.size() - prefix - suffix);
        _editor.getUndoStack()->push(new CodeEditModeCommand(*this, static_cast<int>(prefix), std::move(removed), std::move(added)));
    }

    lastUndoText = newText;
}

//---------------------------------------------------------------------

// Refreshes this Code editing mode with current native source code and moves to the last scroll and cursor positions
ViewRestoringCodeEditMode::ViewRestoringCodeEditMode(MultiModeEditor& editor)
    : CodeEditMode(editor)
{
}

void ViewRestoringCodeEditMode::refreshFromVisual()
{
    CodeEditMode::refreshFromVisual();

    auto vbar = verticalScrollBar();
    vbar->setValue(lastVertScrollBarValue);

    auto cur = textCursor();
    cur.setPosition(lastCursorSelectionStart);
    cur.setPosition(lastCursorSelectionEnd, QTextCursor::KeepAnchor);
    setFocus();
    setTextCursor(cur);
}

// Propagates source code from this Code editing mode to your editor implementation and stores
// the last scrollbar and cursor positions
bool ViewRestoringCodeEditMode::propagateToVisual()
{
    auto vbar = verticalScrollBar();
    lastVertScrollBarValue = vbar->value();

    auto cur = textCursor();
    lastCursorSelectionStart = cur.selectionStart();
    lastCursorSelectionEnd = cur.selectionEnd();

    return CodeEditMode::propagateToVisual();
}

//---------------------------------------------------------------------

CodeEditModeCommand::CodeEditModeCommand(CodeEditMode& owner, int position, QString removedText, QString addedText)
    : _owner(owner)
    , _position(position)
    , _removedText(std::move(removedText))
    , _addedText(std::move(addedText))
    , _totalChange(static_cast<int>(_removedText.size() + _addedText.size()))
{
    refreshText();
}

void CodeEditModeCommand::undo()
{
    QUndoCommand::undo();
    _owner.applyPatchWithoutUndoHistory(_position, static_cast<int>(_addedText.size()), _removedText);
}

void CodeEditModeCommand::redo()
{
    if (!_dryRun)
        _owner.applyPatchWithoutUndoHistory(_position, static_cast<int>(_removedText.size()), _addedText);

    _dryRun = false;

    QUndoCommand::redo();
}

int CodeEditModeCommand::id() const
{
    return 1000 + 1;
}

bool CodeEditModeCommand::mergeWith(const QUndoCommand* other)
{
    const CodeEditModeCommand* otherCmd = dynamic_cast<const CodeEditModeCommand*>(other);
    if (!otherCmd || &_owner != &otherCmd->_owner) return false;

    if (_totalChange + otherCmd->_totalChange >= 64) return false;

    // Merge consecutive typing, backspace, or forward delete
    if (_removedText.isEmpty() && otherCmd->_removedText.isEmpty() &&
        otherCmd->_position == _position + static_cast<int>(_addedText.size()))
    {
        _addedText += otherCmd->_addedText;
    }
    else if (_addedText.isEmpty() && otherCmd->_addedText.isEmpty() &&
             otherCmd->_position + static_cast<int>(otherCmd->_removedText.size()) == _position)
    {
        _position = otherCmd->_position;
        _removedText.prepend(otherCmd->_removedText);
    }
    else if (_addedText.isEmpty() && otherCmd->_addedText.isEmpty() &&
             otherCmd->_position == _position)
    {
        _removedText.append(otherCmd->_removedText);
    }
    else
    {
        return false;
    }

    _totalChange += otherCmd->_totalChange;
    refreshText();
    return true;
}

void CodeEditModeCommand::refreshText()
{
    if (_totalChange == 1)
        setText("Code edit, changed 1 character");
    else
        setText(QString("Code edit, changed %1 characters").arg(_totalChange));
}
