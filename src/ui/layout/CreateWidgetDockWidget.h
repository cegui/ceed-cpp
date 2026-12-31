#ifndef CREATEWIDGETDOCKWIDGET_H
#define CREATEWIDGETDOCKWIDGET_H

#include <QDockWidget>

// This lists available widgets you can create and allows their creation (by drag N drop)

namespace Ui {
class CreateWidgetDockWidget;
}

class QLineEdit;
class QToolButton;
class QTreeWidgetItem;
class WidgetTypeListWidget;

class CreateWidgetDockWidget : public QDockWidget
{
    Q_OBJECT

public:

    explicit CreateWidgetDockWidget(QWidget *parent = nullptr);
    virtual ~CreateWidgetDockWidget() override;

    void populate();
    void refreshRecent();

private:

    void applyFilter();
    void setGridView(bool enabled);

    Ui::CreateWidgetDockWidget *ui;
    QLineEdit* _filterEdit = nullptr;
    QToolButton* _gridButton = nullptr;
    WidgetTypeListWidget* _grid = nullptr;
    QTreeWidgetItem* _recentItem = nullptr; // Owned by ui->tree, nullptr before populate()
    QStringList _types;
};

#endif // CREATEWIDGETDOCKWIDGET_H
