#include "src/ui/layout/PropertyPanel.h"
#include "src/ui/layout/LayoutManipulator.h"
#include "src/ui/layout/LayoutScene.h"
#include "src/Application.h"
#include "src/util/Settings.h"
#include <CEGUI/Window.h>
#include <QtnProperty/Property.h>
#include <QtnProperty/PropertySet.h>
#include <QtnProperty/PropertyView.h>
#include <QtnProperty/PropertyWidget.h>
#include <qboxlayout.h>
#include <qclipboard.h>
#include <qgridlayout.h>
#include <qlabel.h>
#include <qlineedit.h>
#include <qmenu.h>
#include <qsettings.h>
#include <qspinbox.h>
#include <qtoolbutton.h>
#include <algorithm>
#include <set>

static const QString favouritesKey = "propertyView/favourites";

bool PropertyPanel::_applyingFilter = false;

static QToolButton* createFilterButton(const QString& iconPath, const QString& toolTip)
{
    auto button = new QToolButton();
    button->setIcon(QIcon(iconPath));
    button->setToolTip(toolTip);
    button->setCheckable(true);
    button->setAutoRaise(true);
    return button;
}

PropertyPanel::PropertyPanel(QWidget* parent)
    : QWidget(parent)
    , _favourites(qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->value(favouritesKey).toStringList())
{
    auto app = qobject_cast<Application*>(qApp);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(4);

    // Position, size and alignment

    _geometryBox = new QWidget(this);
    auto grid = new QGridLayout(_geometryBox);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);
    const char* const names[] = { "X", "Y", "Width", "Height" };
    for (int i = 0; i < 4; ++i)
    {
        grid->addWidget(new QLabel(names[i]), i, 0);
        for (int j = 0; j < 2; ++j)
        {
            const bool isPixels = (j == 1);
            auto field = new QDoubleSpinBox();
            field->setObjectName(QString("geometry%1%2").arg(names[i]).arg(isPixels ? "Pixels" : "Relative"));
            field->setRange(-100000.0, 100000.0);
            field->setDecimals(isPixels ? 2 : 4);
            field->setSingleStep(isPixels ? 1.0 : 0.01);
            field->setSuffix(isPixels ? " px" : "");
            field->setToolTip(isPixels ? "Pixels, added to the relative part" : "Part of the parent, 1 is the whole parent");
            field->setKeyboardTracking(false);
            field->setFocusPolicy(Qt::StrongFocus);
            field->setMinimumWidth(60);
            connect(field, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, i, isPixels](double value)
            {
                if (!_updatingFields && _scene) _scene->setGeometryOfSelectedWidgets(i, isPixels, static_cast<float>(value));
            });
            _geometryFields[i][j] = field;
            grid->addWidget(field, i, j + 1);
        }
    }
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);

    auto alignLayout = new QHBoxLayout();
    alignLayout->setSpacing(2);
    for (const char* id : { "align_hleft", "align_hcentre", "align_hright", "align_vtop", "align_vcentre", "align_vbottom" })
    {
        auto button = new QToolButton();
        button->setDefaultAction(app->getAction(QString("layout/") + id));
        button->setAutoRaise(true);
        button->setIconSize(QSize(20, 20));
        alignLayout->addWidget(button);
    }
    alignLayout->addStretch(1);
    grid->addLayout(alignLayout, 4, 0, 1, 3);
    layout->addWidget(_geometryBox);

    // Filter

    _filterEdit = new QLineEdit();
    _filterEdit->setObjectName("propertyFilter");
    _filterEdit->setPlaceholderText("Search properties");
    _filterEdit->setClearButtonEnabled(true);
    _changedButton = createFilterButton(":/icons/property_inspecting/changed.png", "Show only changed properties");
    _changedButton->setObjectName("propertyFilterChanged");
    _favouritesButton = createFilterButton(":/icons/property_inspecting/star.png", "Show only favourites (right-click a property to add it)");
    _favouritesButton->setObjectName("propertyFilterFavourites");

    auto filterLayout = new QHBoxLayout();
    filterLayout->setSpacing(2);
    filterLayout->addWidget(_filterEdit, 1);
    filterLayout->addWidget(_changedButton);
    filterLayout->addWidget(_favouritesButton);
    layout->addLayout(filterLayout);

    _propertyWidget = new QtnPropertyWidget(this);
    _propertyWidget->setParts(QtnPropertyWidgetPartsDescriptionPanel);
    layout->addWidget(_propertyWidget, 1);

    // Coalesces bursts of property changes into a single filter and geometry refresh
    _updateTimer.setSingleShot(true);
    _updateTimer.setInterval(0);
    connect(&_updateTimer, &QTimer::timeout, this, [this]()
    {
        applyFilter();
        updateGeometryFields();
    });
    auto updateLater = [this]() { _updateTimer.start(); };
    connect(_filterEdit, &QLineEdit::textChanged, this, updateLater);
    connect(_changedButton, &QToolButton::toggled, this, updateLater);
    connect(_favouritesButton, &QToolButton::toggled, this, updateLater);
    connect(_propertyWidget, &QtnPropertyWidget::propertySetChanged, this, updateLater);
    connect(_propertyWidget->propertyView(), &QtnPropertyView::propertiesChanged, this, [this](QtnPropertyChangeReason reason)
    {
        if (reason & QtnPropertyChangeReasonValue) _updateTimer.start();
    });

    auto view = _propertyWidget->propertyView();
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view, &QWidget::customContextMenuRequested, this, &PropertyPanel::showContextMenu);

    updateGeometryFields();
}

void PropertyPanel::setScene(LayoutScene* scene)
{
    _scene = scene;
    _updateTimer.start();
}

void PropertyPanel::focusFilter()
{
    _filterEdit->selectAll();
    _filterEdit->setFocus();
}

void PropertyPanel::clearFilter()
{
    _filterEdit->clear();
    _changedButton->setChecked(false);
    _favouritesButton->setChecked(false);
    applyFilter();
}

void PropertyPanel::applyFilter()
{
    _applyingFilter = true;

    const QStringList words = _filterEdit->text().split(' ', Qt::SkipEmptyParts);
    if (words.empty() && !_changedButton->isChecked() && !_favouritesButton->isChecked())
    {
        for (const auto& category : _openedCategories)
            if (category) category->addState(QtnPropertyStateCollapsed);
        _openedCategories.clear();
    }

    if (auto set = _propertyWidget->propertySet())
        filterProperties(*set, words);

    _applyingFilter = false;
}

// Returns true if any property stays visible
bool PropertyPanel::filterProperties(QtnPropertySet& set, const QStringList& words)
{
    const bool onlyChanged = _changedButton->isChecked();
    const bool onlyFavourites = _favouritesButton->isChecked();
    const bool isActive = !words.empty() || onlyChanged || onlyFavourites;

    bool anyVisible = false;
    for (QtnPropertyBase* child : set.childProperties())
    {
        bool visible = true;
        if (auto category = child->asPropertySet())
        {
            visible = filterProperties(*category, words) || !isActive;
            if (visible && isActive && category->isCollapsed())
            {
                category->removeState(QtnPropertyStateCollapsed);
                _openedCategories.emplace_back(category);
            }
        }
        else if (isActive)
        {
            const QString name = child->name();
            visible = std::all_of(words.cbegin(), words.cend(), [&name](const QString& word) { return name.contains(word, Qt::CaseInsensitive); })
                    && (!onlyFavourites || _favourites.contains(name))
                    && (!onlyChanged || (_scene && _scene->isPropertyChangedInSelection(name)));
        }

        if (visible != child->isVisible())
        {
            if (visible)
                child->removeState(QtnPropertyStateInvisible);
            else
                child->addState(QtnPropertyStateInvisible);
        }
        anyVisible |= visible;
    }
    return anyVisible;
}

void PropertyPanel::updateGeometryFields()
{
    std::set<LayoutManipulator*> selectedWidgets;
    if (_scene) _scene->collectSelectedWidgets(selectedWidgets);
    _geometryBox->setEnabled(!selectedWidgets.empty());

    const CEGUI::Window* widget = selectedWidgets.empty() ? nullptr : (*selectedWidgets.begin())->getWidget();
    const CEGUI::UVector2 pos = widget ? widget->getPosition() : CEGUI::UVector2();
    const CEGUI::USize size = widget ? widget->getSize() : CEGUI::USize();
    const CEGUI::UDim values[] = { pos.d_x, pos.d_y, size.d_width, size.d_height };

    _updatingFields = true;
    for (int i = 0; i < 4; ++i)
    {
        _geometryFields[i][0]->setValue(static_cast<double>(values[i].d_scale));
        _geometryFields[i][1]->setValue(static_cast<double>(values[i].d_offset));
    }
    _updatingFields = false;
}

void PropertyPanel::showContextMenu(const QPoint& pos)
{
    auto view = _propertyWidget->propertyView();

    // Walks up from sub-properties like Position/X to the top-level property below the category
    QtnPropertyBase* property = view->getPropertyAt(pos);
    while (property && !property->asPropertySet())
    {
        QtnPropertyBase* parent = view->getPropertyParent(property);
        if (!parent || parent->asPropertySet()) break;
        property = parent;
    }
    if (!property || property->asPropertySet()) return;

    const QString name = property->name();
    const bool isFavourite = _favourites.contains(name);

    QMenu menu(this);
    menu.addAction(QIcon(isFavourite ? ":/icons/property_inspecting/star.png" : ":/icons/property_inspecting/star_filled.png"),
                   isFavourite ? "Remove from Favourites" : "Add to Favourites", this, [this, name, isFavourite]() { setFavourite(name, !isFavourite); });
    menu.addAction(QIcon(":/icons/actions/copy.png"), "Copy Name", this, [name]() { QApplication::clipboard()->setText(name); });
    menu.exec(view->viewport()->mapToGlobal(pos));
}

void PropertyPanel::setFavourite(const QString& propertyName, bool favourite)
{
    _favourites.removeAll(propertyName);
    if (favourite) _favourites.append(propertyName);
    qobject_cast<Application*>(qApp)->getSettings()->getQSettings()->setValue(favouritesKey, _favourites);
    _updateTimer.start();
}
