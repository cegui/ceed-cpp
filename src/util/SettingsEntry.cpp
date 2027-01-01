#include "src/util/SettingsEntry.h"
#include "src/util/SettingsSection.h"
#include "src/util/SettingsCategory.h"
#include "src/util/Settings.h"
//#include "src/Application.h" // an alternative way to obtain QSettings without category pointer
#include "qsettings.h"
#include <algorithm>

SettingsEntry::SettingsEntry(SettingsSection& section, const QString& name, const QVariant& defaultValue, const QString& label,
                             const QString& help, const QString& widgetHint, bool changeRequiresRestart, int sortingWeight,
                             SettingOptionList&& optionList)
    : _section(section)
    , _name(name)
    , _label(label.isEmpty() ? name : label)
    , _help(help)
    , _widgetHint(widgetHint)
    , _value(defaultValue)
    , _editedValue(defaultValue)
    , _defaultValue(defaultValue)
    , _optionList(std::move(optionList))
    , _sortingWeight(sortingWeight)
    , _changeRequiresRestart(changeRequiresRestart)
{
}

SettingsEntry::~SettingsEntry()
{
}

// Retrieves a unique path in the qsettings tree, this can be used by persistence providers for example
QString SettingsEntry::getPath() const
{
    return _section.getPath() + "/" + _name;
}

void SettingsEntry::setRange(const QVariant& minValue, const QVariant& maxValue)
{
    _minValue = minValue;
    _maxValue = maxValue;
    sanitizeValue(_value);
    sanitizeValue(_editedValue);
}

bool SettingsEntry::sanitizeValue(QVariant& val) const
{
    if (val.metaType() != _defaultValue.metaType() && !val.convert(_defaultValue.metaType()))
        return false;

    const int typeId = _defaultValue.metaType().id();
    if (typeId == QMetaType::Int)
    {
        int v = val.toInt();
        if (_minValue.isValid()) v = std::max(v, _minValue.toInt());
        if (_maxValue.isValid()) v = std::min(v, _maxValue.toInt());
        val = v;
    }
    else if (typeId == QMetaType::Double || typeId == QMetaType::Float)
    {
        double v = val.toDouble();
        if (_minValue.isValid()) v = std::max(v, _minValue.toDouble());
        if (_maxValue.isValid()) v = std::min(v, _maxValue.toDouble());
        val = (typeId == QMetaType::Float) ? QVariant(static_cast<float>(v)) : QVariant(v);
    }

    return true;
}

void SettingsEntry::setValue(const QVariant& val, bool storeImmediately)
{
    const QVariant prevValue = _value;

    QVariant copy = val;
    if (!sanitizeValue(copy)) return;

    _value = copy;
    _editedValue = copy;

    if (storeImmediately) store();

    if (prevValue != _value)
        emit valueChanged(_value);
}

void SettingsEntry::setEditedValue(const QVariant& val)
{
    QVariant copy = val;
    if (!sanitizeValue(copy)) return;
    _editedValue = copy;
}

void SettingsEntry::applyChanges()
{
    if (_value != _editedValue)
    {
        setValue(_editedValue);

        if (_changeRequiresRestart)
        {
            //qobject_cast<Application*>(qApp)->getSettings().markRequiresRestart();
            _section.getCategory().getSettings().markRequiresRestart();
        }
    }
}

void SettingsEntry::load()
{
    //QSettings* qsettings = qobject_cast<Application*>(qApp)->getSettings().getQSettings();
    QSettings* qsettings = _section.getCategory().getSettings().getQSettings();
    QVariant val = qsettings->value(getPath());
    if (val.isNull()) val = _defaultValue;
    setValue(val, false);
}

void SettingsEntry::store()
{
    //QSettings* qsettings = qobject_cast<Application*>(qApp)->getSettings().getQSettings();
    QSettings* qsettings = _section.getCategory().getSettings().getQSettings();
    qsettings->setValue(getPath(), _value);
}
