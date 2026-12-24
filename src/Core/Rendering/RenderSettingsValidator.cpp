#include "TheStars/Core/RenderSettingsValidator.h"

#include "TheStars/Core/SettingDescriptor.h"

#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>

namespace TheStars
{
namespace
{
constexpr float kOrthonormalTolerance = 1e-4F;

void AddFieldError(ValidationReport& report, std::string_view field, std::string_view message)
{
    Error error{ErrorCode::InvalidSettings, std::string(message)};
    error.Field = std::string(field);
    report.AddError(error);
}

bool CheckFloatField(ValidationReport& report, std::string_view field, float value)
{
    if (!std::isfinite(value))
    {
        AddFieldError(report, field, "Value must be finite.");
        return false;
    }

    const SettingDescriptor* descriptor = FindSettingDescriptor(field);
    if (descriptor == nullptr)
    {
        AddFieldError(report, field, "Setting descriptor is missing.");
        return false;
    }

    if (value < static_cast<float>(descriptor->Minimum)
        || value > static_cast<float>(descriptor->Maximum))
    {
        AddFieldError(report, field, "Value is outside canonical bounds.");
        return false;
    }
    return true;
}

void CheckEnumField(ValidationReport& report, std::string_view field, std::int64_t value)
{
    const SettingDescriptor* descriptor = FindSettingDescriptor(field);
    if (descriptor == nullptr)
    {
        AddFieldError(report, field, "Setting descriptor is missing.");
        return;
    }

    const std::size_t count = descriptor->EnumValueCount < descriptor->EnumValues.size()
        ? descriptor->EnumValueCount
        : descriptor->EnumValues.size();
    for (std::size_t i = 0; i < count; ++i)
    {
        if (descriptor->EnumValues[i] == value)
        {
            return;
        }
    }

    AddFieldError(report, field, "Enumeration value is not supported.");
}
}

ValidationReport RenderSettingsValidator::Validate(const RenderSettings& settings)
{
    ValidationReport report{};
    report.Source = "render";

    CheckFloatField(report, "render.exposure", settings.Exposure);
    CheckEnumField(report, "render.starSizeMode", static_cast<std::int64_t>(settings.SizeMode));
    CheckFloatField(report, "render.angularSigma", settings.AngularSigma);
    CheckFloatField(report, "render.legacyPixelSigma", settings.LegacyPixelSigma);
    CheckFloatField(report, "render.bloomThreshold", settings.BloomThreshold);
    CheckFloatField(report, "render.bloomIntensity", settings.BloomIntensity);
    CheckEnumField(report, "render.bloomMode", static_cast<std::int64_t>(settings.Bloom));
    CheckEnumField(report, "render.toneMapping", static_cast<std::int64_t>(settings.Tonemapping));
    CheckEnumField(report, "render.outputTransform", static_cast<std::int64_t>(settings.Output));
    CheckFloatField(report, "render.extinctionPreview", settings.ExtinctionPreview);
    CheckFloatField(report, "render.dimmingPreview", settings.DimmingPreview);

    return report;
}

ValidationReport RenderSettingsValidator::Validate(const Camera& camera)
{
    ValidationReport report{};
    report.Source = "camera";

    const bool rightFinite = camera.Right.IsFinite();
    const bool upFinite = camera.Up.IsFinite();
    const bool forwardFinite = camera.Forward.IsFinite();
    if (!rightFinite)
    {
        AddFieldError(report, "camera.right", "Vector must be finite.");
    }
    if (!upFinite)
    {
        AddFieldError(report, "camera.up", "Vector must be finite.");
    }
    if (!forwardFinite)
    {
        AddFieldError(report, "camera.forward", "Vector must be finite.");
    }

    if (!std::isfinite(camera.VerticalFovRadians))
    {
        AddFieldError(report, "camera.verticalFovRadians", "Value must be finite.");
    }
    else
    {
        const double fov = static_cast<double>(camera.VerticalFovRadians);
        if (!(fov > 0.0 && fov < std::numbers::pi_v<double>))
        {
            AddFieldError(report, "camera.verticalFovRadians", "Vertical FOV must be in the open interval (0, pi).");
        }
    }

    if (rightFinite && upFinite && forwardFinite)
    {
        Camera basisOnly = camera;
        basisOnly.VerticalFovRadians = 1.0F;
        if (!basisOnly.IsOrthonormal(kOrthonormalTolerance))
        {
            AddFieldError(report, "camera.basis", "Camera basis must be orthonormal.");
        }
    }

    return report;
}

ValidationReport RenderSettingsValidator::Validate(const ViewportCameraState& camera)
{
    ValidationReport report{};
    report.Source = "viewportCamera";

    if (!std::isfinite(camera.YawDegrees))
    {
        AddFieldError(report, "camera.yawDegrees", "Value must be finite.");
    }
    if (!std::isfinite(camera.PitchDegrees))
    {
        AddFieldError(report, "camera.pitchDegrees", "Value must be finite.");
    }
    CheckFloatField(report, "camera.verticalFov", camera.VerticalFovDegrees);

    return report;
}
}
