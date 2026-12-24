#pragma once

#include "Camera.h"
#include "RenderSettings.h"
#include "ValidationReport.h"

namespace TheStars
{
class RenderSettingsValidator
{
public:
    static ValidationReport Validate(const RenderSettings& settings);
    static ValidationReport Validate(const Camera& camera);
    static ValidationReport Validate(const ViewportCameraState& camera);
};
}
