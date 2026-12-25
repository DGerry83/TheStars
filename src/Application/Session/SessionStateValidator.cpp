#include "Application/Session/SessionStateValidator.h"

#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/RenderSettingsValidator.h"

#include <cmath>
#include <string>

namespace TheStars
{
namespace
{
void AddError(ValidationReport& report, const std::string& field, const char* message)
{
    Error error{ErrorCode::InvalidSettings, message};
    error.Field = field;
    report.AddError(error);
}

void AppendErrors(ValidationReport& dst, const ValidationReport& src)
{
    for (const Error& error : src.Errors)
    {
        dst.AddError(error);
    }
}

bool IsValidRotation(float value) noexcept
{
    return std::isfinite(value) && value >= 0.0F && value <= 360.0F;
}

bool HasEmbeddedNul(const std::filesystem::path& path) noexcept
{
    return path.native().find(std::filesystem::path::value_type{0})
        != std::filesystem::path::string_type::npos;
}
} // namespace

ValidationReport SessionStateValidator::Validate(const SessionState& session)
{
    ValidationReport report;
    report.Source = "session";

    if (session.SchemaVersion != 1)
    {
        AddError(report, "schemaVersion", "Session schema version must be 1.");
    }
    if (session.AlgorithmVersion != 1 || session.AlgorithmVersion != session.Recipe.AlgorithmVersion)
    {
        AddError(report, "algorithmVersion", "Session algorithm version must be 1 and match recipe algorithm version.");
    }

    AppendErrors(report, RenderSettingsValidator::Validate(session.Render));
    AppendErrors(report, RenderSettingsValidator::Validate(session.ViewportCamera));

    if (!IsValidRotation(session.Rotation.X))
    {
        AddError(report, "catalog.rotationX", "Rotation X must be finite and within [0, 360] degrees.");
    }
    if (!IsValidRotation(session.Rotation.Y))
    {
        AddError(report, "catalog.rotationY", "Rotation Y must be finite and within [0, 360] degrees.");
    }
    if (!IsValidRotation(session.Rotation.Z))
    {
        AddError(report, "catalog.rotationZ", "Rotation Z must be finite and within [0, 360] degrees.");
    }

    if (HasEmbeddedNul(session.ActiveCatalogPath))
    {
        AddError(report, "activeCatalogPath", "Active catalog path must not contain NUL characters.");
    }

    AppendErrors(report, GenerationSettingsValidator::Validate(session.Recipe));
    return report;
}
} // namespace TheStars
