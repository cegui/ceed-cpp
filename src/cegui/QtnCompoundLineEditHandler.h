#ifndef QTNCOMPOUNDLINEEDITHANDLER_H
#define QTNCOMPOUNDLINEEDITHANDLER_H

#include "QtnProperty/Delegates/Utils/PropertyEditorHandler.h"
#include "QtnProperty/MultiProperty.h"
#include <qlineedit.h>

// Main row editor for compound CEGUI properties such as UDim, UVector2, USize, URect, UBox and ColourRect.
// Accepts CEGUI string format (e.g. "{{0.5,0},{0,10}}") without expanding sub-properties and ignores invalid text.
class QtnCompoundLineEditHandler : public QtnPropertyEditorHandler<QtnPropertyBase, QLineEdit>
{
public:

    QtnCompoundLineEditHandler(QtnPropertyDelegate* delegate, QLineEdit& editor)
        : QtnPropertyEditorHandler(delegate, editor)
    {
        updateEditor();
        editor.installEventFilter(this);
        QObject::connect(&editor, &QLineEdit::editingFinished, this, &QtnCompoundLineEditHandler::updateValue);
    }

protected:

    void updateEditor() override
    {
        editor().setReadOnly(!stateProperty()->isEditableByUser());
        if (stateProperty()->isMultiValue())
        {
            editor().clear();
            editor().setPlaceholderText(QtnMultiProperty::getMultiValuePlaceholder());
        }
        else
        {
            QString str;
            property().toStr(str);
            editor().setText(str);
            editor().selectAll();
        }
    }

    void updateValue()
    {
        if (canApply())
        {
            const QString text = editor().text().trimmed();
            QString current;
            property().toStr(current);
            if (!text.isEmpty() && text != current)
                property().fromStr(text, delegate()->editReason());
        }

        applyReset();
    }
};

#endif // QTNCOMPOUNDLINEEDITHANDLER_H
