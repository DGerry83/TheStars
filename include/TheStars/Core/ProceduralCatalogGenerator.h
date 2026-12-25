#pragma once

#include "Catalog.h"
#include "GenerationSettings.h"
#include "Result.h"

#include <atomic>

namespace TheStars
{
class ProceduralCatalogGenerator
{
public:
    // Validates the complete recipe first; returns validated immutable catalog or failure without partial output.
    // Optional cancelFlag is polled only at loop/sort/validation safe points and yields ErrorCode::Cancelled.
    static Result<Catalog> Generate(
        const GenerationRecipe& recipe,
        const std::atomic<bool>* cancelFlag = nullptr);
};
}
