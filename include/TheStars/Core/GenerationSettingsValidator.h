#pragma once

#include "GenerationSettings.h"
#include "ValidationReport.h"

namespace TheStars
{
class GenerationSettingsValidator
{
public:
    static ValidationReport Validate(const GenerationSettings& settings);
    static ValidationReport Validate(const GenerationRecipe& recipe);
};
}
