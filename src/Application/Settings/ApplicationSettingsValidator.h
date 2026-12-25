#pragma once

#include "Application/Settings/ApplicationSettings.h"
#include "TheStars/Core/ValidationReport.h"

namespace TheStars
{
class ApplicationSettingsValidator
{
public:
    static ValidationReport Validate(const ApplicationSettings& settings);
};
} // namespace TheStars
