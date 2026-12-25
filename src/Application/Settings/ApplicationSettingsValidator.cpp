#include "Application/Settings/ApplicationSettingsValidator.h"

#include "TheStars/Core/SettingDescriptor.h"

#include <string>

namespace TheStars
{
namespace
{
constexpr int kMinWindowClientWidth = 1024;
constexpr int kMaxWindowClientWidth = 16384;
constexpr int kMinWindowClientHeight = 640;
constexpr int kMaxWindowClientHeight = 16384;
constexpr int kMinPanelWidth = 320;
constexpr int kMaxPanelWidth = 520;

void AddError(ValidationReport& report, const std::string& field, const char* message)
{
    Error error{ErrorCode::InvalidSettings, message};
    error.Field = field;
    report.AddError(error);
}

bool IsEnumValueAllowed(const char* descriptorId, std::int64_t value) noexcept
{
    const SettingDescriptor* descriptor = FindSettingDescriptor(descriptorId);
    if (descriptor == nullptr)
    {
        return false;
    }
    for (std::size_t i = 0; i < descriptor->EnumValueCount && i < descriptor->EnumValues.size(); ++i)
    {
        if (descriptor->EnumValues[i] == value)
        {
            return true;
        }
    }
    return false;
}

bool HasEmbeddedNul(const std::filesystem::path& path) noexcept
{
    return path.native().find(std::filesystem::path::value_type{0})
        != std::filesystem::path::string_type::npos;
}
} // namespace

ValidationReport ApplicationSettingsValidator::Validate(const ApplicationSettings& settings)
{
    ValidationReport report;
    report.Source = "applicationSettings";

    if (settings.SchemaVersion != 1)
    {
        AddError(report, "schemaVersion", "Settings schema version must be 1.");
    }
    if (!IsEnumValueAllowed("export.faceSize", static_cast<std::int64_t>(settings.Export.FaceSize)))
    {
        AddError(report, "export.faceSize", "Export face size is not a supported enum value.");
    }
    if (!IsEnumValueAllowed("export.format", static_cast<std::int64_t>(settings.Export.Format)))
    {
        AddError(report, "export.format", "Export format is not a supported enum value.");
    }
    if (!IsEnumValueAllowed("application.uiScale", static_cast<std::int64_t>(settings.UiScale)))
    {
        AddError(report, "application.uiScale", "UI scale must be one of 100, 125, 150, 200 percent.");
    }

    if (settings.Window.ClientWidth < kMinWindowClientWidth || settings.Window.ClientWidth > kMaxWindowClientWidth)
    {
        AddError(report, "window.clientWidth", "Window client width is outside allowed bounds.");
    }
    if (settings.Window.ClientHeight < kMinWindowClientHeight || settings.Window.ClientHeight > kMaxWindowClientHeight)
    {
        AddError(report, "window.clientHeight", "Window client height is outside allowed bounds.");
    }
    if (settings.Window.SettingsPanelWidth < kMinPanelWidth || settings.Window.SettingsPanelWidth > kMaxPanelWidth)
    {
        AddError(report, "window.settingsPanelWidth", "Settings panel width must be within 320-520 pixels.");
    }

    if (HasEmbeddedNul(settings.Export.OutputFolder))
    {
        AddError(report, "export.outputFolder", "Export output folder path must not contain NUL characters.");
    }

    return report;
}
} // namespace TheStars
