#pragma once

#include "Catalog.h"
#include "GenerationSettings.h"
#include "Result.h"

namespace TheStars
{
class ProceduralCatalogGenerator
{
public:
    // Validates the complete recipe first; returns validated immutable catalog or failure without partial output.
    static Result<Catalog> Generate(const GenerationRecipe& recipe);
};
}
