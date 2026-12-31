#ifndef PROPERTYPANEL_H
#define PROPERTYPANEL_H

#include <qwidget.h>
#include <qpointer.h>
#include <qtimer.h>
#include <vector>

class LayoutScene;
class QDoubleSpinBox;
class QLineEdit;
class QToolButton;
class QtnPropertyBase;
class QtnPropertySet;
class QtnPropertyWidget;

// Property list with a filter and quick access to position, size and alignment
class PropertyPanel : public QWidget
{
    Q_OBJECT

public:

    PropertyPanel(QWidget* parent = nullptr);

    QtnPropertyWidget* getPropertyWidget() const { return _propertyWidget; }
    void setScene(LayoutScene* scene);
    void focusFilter();
    void clearFilter();

    // Categories opened by the filter should not be remembered as opened by the user
    static bool isApplyingFilter() { return _applyingFilter; }

protected:

    void applyFilter();
    bool filterProperties(QtnPropertySet& set, const QStringList& words);
    void updateGeometryFields();
    void showContextMenu(const QPoint& pos);
    void setFavourite(const QString& propertyName, bool favourite);

    static bool _applyingFilter;

    QPointer<LayoutScene> _scene;
    QtnPropertyWidget* _propertyWidget = nullptr;
    QLineEdit* _filterEdit = nullptr;
    QToolButton* _changedButton = nullptr;
    QToolButton* _favouritesButton = nullptr;
    QWidget* _geometryBox = nullptr;
    QDoubleSpinBox* _geometryFields[4][2] = {}; // X, Y, width and height spinboxes for relative and pixel values
    QStringList _favourites;
    std::vector<QPointer<QtnPropertyBase>> _openedCategories;
    QTimer _updateTimer;
    bool _updatingFields = false;
};

#endif // PROPERTYPANEL_H
