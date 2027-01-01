#ifndef QTNPROPERTY2DRotation_H
#define QTNPROPERTY2DRotation_H

#include "QtnProperty/Core/PropertyFloat.h"
#include "QtnProperty/Auxiliary/PropertyTemplates.h"
#include <src/cegui/CEGUIUtils.h> // for stream operators and string conversion
#include <CEGUI/PropertyHelper.h>

// Simplified 2D rotation edited as a float angle in degrees and saved as a glm::quat
class QtnProperty2DRotationBase : public QtnSinglePropertyBaseAs<QtnPropertyFloatBase, glm::quat>
{
    Q_OBJECT

    QtnProperty2DRotationBase(const QtnProperty2DRotationBase &other) Q_DECL_EQ_DELETE;

public:

    explicit QtnProperty2DRotationBase(QObject* parent = nullptr)
        : QtnSinglePropertyBaseAs<QtnPropertyFloatBase, glm::quat>(parent)
    {
    }

protected:

    static float normalizeAngle(float angle)
    {
        if (!std::isfinite(angle)) return 0.f;
        angle = std::fmodf(angle, 360.f);
        if (angle < 0.f) angle += 360.f;
        return angle;
    }

    bool fromActualValue(ValueType actualValue, BaseValueTypeStore& baseValue) const override
    {
        // Normalize before glm::angle so non-unit quaternions (|w| > 1) do not produce NaN
        const float len = glm::length(actualValue);
        const glm::quat unit = (len > 0.f && std::isfinite(len)) ? (actualValue / len) : glm::quat(1.f, 0.f, 0.f, 0.f);
        // TODO: support extracting a 2D angle from quaternion rotated not along Z
        baseValue = normalizeAngle(glm::degrees(glm::angle(unit)));
        return true;
    }

    bool toActualValue(ValueTypeStore& actualValue, BaseValueType baseValue) const override
    {
        // Z axis goes through the screen, 2D objects are rotated around it
        actualValue = glm::angleAxis(glm::radians(normalizeAngle(baseValue)), glm::vec3(0.f, 0.f, 1.f));
        return true;
    }

    bool toStrImpl(QString& str) const override
    {
        str = CEGUIUtils::stringToQString(CEGUI::PropertyHelper<glm::quat>().toString(value()));
        return true;
    }

    bool fromStrImpl(const QString& str, QtnPropertyChangeReason reason) override
    {
        try
        {
            const glm::quat q = CEGUI::PropertyHelper<glm::quat>().fromString(CEGUIUtils::qStringToString(str));
            const float len = glm::length(q);
            if (!(len > 0.f) || !std::isfinite(len)) return false;
            return setValue(q / len, reason);
        }
        catch (...)
        {
        }

        return false;
    }
};

P_PROPERTY_DECL_EQ_OPERATORS(QtnProperty2DRotationBase, glm::quat)

class QtnProperty2DRotationCallback : public QtnSinglePropertyCallback<QtnProperty2DRotationBase>
{
    Q_OBJECT

    QtnProperty2DRotationCallback(const QtnProperty2DRotationCallback &other) Q_DECL_EQ_DELETE;

public:
    Q_INVOKABLE explicit QtnProperty2DRotationCallback(QObject *parent = nullptr)
        : QtnSinglePropertyCallback<QtnProperty2DRotationBase>(parent)
    {
    }

    P_PROPERTY_DECL_MEMBER_OPERATORS2(
        QtnProperty2DRotationCallback, QtnProperty2DRotationBase)
};

class QtnProperty2DRotation : public QtnSinglePropertyValue<QtnProperty2DRotationBase>
{
    Q_OBJECT

    QtnProperty2DRotation(const QtnProperty2DRotation &other) Q_DECL_EQ_DELETE;

public:
    Q_INVOKABLE explicit QtnProperty2DRotation(QObject *parent = nullptr)
        : QtnSinglePropertyValue<QtnProperty2DRotationBase>(parent)
    {
    }

    P_PROPERTY_DECL_MEMBER_OPERATORS2(QtnProperty2DRotation, QtnProperty2DRotationBase)
};

#endif // QTNPROPERTY2DRotation_H
