#ifndef CODEEDITMODE_H
#define CODEEDITMODE_H

#include "src/editors/MultiModeEditor.h"
#include "qtextedit.h"

// This is the most used alternative editing mode that allows you to edit raw code.
// Raw code is mostly XML in CEGUI formats but can be anything else in a generic sense.

class CodeEditMode : public QTextEdit, public IEditMode
{
public:

    CodeEditMode(MultiModeEditor& editor);

    // QTextEdit
    virtual void keyPressEvent(QKeyEvent* event) override;

    // IEditMode
    virtual void activate(MainWindow& mainWindow, bool editorActivated) override;
    virtual bool deactivate(MainWindow& mainWindow, bool editorDeactivated) override;

    // Returns native source code from your editor implementation
    virtual QString getNativeCode() = 0;
    // Synchronizes your editor implementation with given native source code
    virtual bool propagateNativeCode(const QString& code) = 0;

    virtual void refreshFromVisual();
    virtual bool propagateToVisual();
    void setCodeWithoutUndoHistory(const QString& code);
    void applyPatchWithoutUndoHistory(int position, int removeCount, const QString& insertText);

protected slots:

    void slot_contentsChange(int position, int charsRemoved, int charsAdded);

protected:

    bool ignoreUndoCommands = false;
    QString lastUndoText;
};

class ViewRestoringCodeEditMode : public CodeEditMode
{
public:

    ViewRestoringCodeEditMode(MultiModeEditor& editor);

    virtual void refreshFromVisual() override;
    virtual bool propagateToVisual() override;

protected:

    int lastVertScrollBarValue = 0;
    int lastCursorSelectionEnd = 0;
    int lastCursorSelectionStart = 0;
};

// Stores a minimal text patch per edit instead of full document copies
class CodeEditModeCommand : public QUndoCommand
{
public:

    CodeEditModeCommand(CodeEditMode& owner, int position, QString removedText, QString addedText);

    virtual void undo() override;
    virtual void redo() override;
    virtual int id() const override;
    virtual bool mergeWith(const QUndoCommand* other) override;

    void refreshText();

protected:

    CodeEditMode& _owner;
    int _position = 0;
    QString _removedText;
    QString _addedText;
    int _totalChange = 0;
    bool _dryRun = true;
};

#endif // CODEEDITMODE_H
