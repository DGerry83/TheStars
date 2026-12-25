#pragma once

#include <cstdint>
#include <filesystem>

namespace TheStars
{
struct ExportDefaults
{
    std::uint32_t FaceSize = 1024U;
    int Format = 0;
    bool IncludeRecipe = true;
    // Empty path = unset; composition resolves last-used or Documents/TheStars/Exports.
    std::filesystem::path OutputFolder{};

    bool operator==(const ExportDefaults&) const = default;
};

struct WindowPreferences
{
    int ClientWidth = 1600;
    int ClientHeight = 900;
    int SettingsPanelWidth = 380;

    bool operator==(const WindowPreferences&) const = default;
};

struct ApplicationSettings
{
    int SchemaVersion = 1;
    ExportDefaults Export{};
    WindowPreferences Window{};
    bool Vsync = true;
    int UiScale = 100;
    bool GpuTimings = true;

    bool operator==(const ApplicationSettings&) const = default;
};
} // namespace TheStars
