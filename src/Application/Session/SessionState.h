#pragma once

#include "TheStars/Core/Camera.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/RenderSettings.h"

#include <filesystem>

namespace TheStars
{
struct SessionState
{
    int SchemaVersion = 1;
    int AlgorithmVersion = 1;
    ViewportCameraState ViewportCamera{};
    std::filesystem::path ActiveCatalogPath{};
    EulerDegrees Rotation{};
    RenderSettings Render{};
    GenerationRecipe Recipe{};

    bool operator==(const SessionState&) const = default;
};
} // namespace TheStars
