#ifndef LAYOUTCODEPREVIEW_H
#define LAYOUTCODEPREVIEW_H

#include <qplaintextedit.h>
#include <qtimer.h>

class LayoutVisualMode;

// Read-only XML preview next to the layout canvas that follows edits and selection
class LayoutCodePreview : public QPlainTextEdit
{
    Q_OBJECT

public:

    LayoutCodePreview(LayoutVisualMode& visualMode);

    void refreshLater();

protected:

    virtual void showEvent(QShowEvent* event) override;

    void refresh();
    void showSelectedWidget();

    LayoutVisualMode& _visualMode;
    QTimer _refreshTimer;
};

#endif // LAYOUTCODEPREVIEW_H
