#pragma once

#include "ImGuiStyle.h"

#include "Application/Generator/GeneratorViewState.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/RenderSettings.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace TheStars
{
struct RenderStatistics;

enum class GeneratorViewTab : std::uint32_t
{
    Starfield = 0,
    Export = 1,
    Performance = 2
};

enum GeneratorViewActionFlag : std::uint32_t
{
    kViewActionNone = 0,
    kViewActionLoadCatalogDialog = 1U << 0,
    kViewActionSaveCatalog = 1U << 1,
    kViewActionSaveCatalogAs = 1U << 2,
    kViewActionNewProceduralSky = 1U << 3,
    kViewActionDeleteConfirmed = 1U << 4,
    kViewActionUnlockConfirmed = 1U << 5,
    kViewActionProtectCatalog = 1U << 6,
    kViewActionLoadRecipeDialog = 1U << 7,
    kViewActionSaveRecipeDialog = 1U << 8,
    kViewActionGenerate = 1U << 9,
    kViewActionChooseExportFolder = 1U << 10,
    kViewActionStartExport = 1U << 11,
    kViewActionOpenBrowseFolder = 1U << 12,
    kViewActionExitRequested = 1U << 13,
    kViewActionResetCameraView = 1U << 14,
    kViewActionToggleUiVisible = 1U << 15,
    kViewActionOverwriteConfirmed = 1U << 16,
    kViewActionOverwriteCancelled = 1U << 17,
    kViewActionDismissError = 1U << 18,
    kViewActionCancelGeneration = 1U << 19,
    kViewActionResetStatistics = 1U << 20
};

struct GeneratorRect
{
    float Left = 0.0F;
    float Top = 0.0F;
    float Right = 0.0F;
    float Bottom = 0.0F;

    bool operator==(const GeneratorRect&) const = default;
};

struct GeneratorLayout
{
    GeneratorRect Menu{};
    GeneratorRect Status{};
    GeneratorRect Panel{};
    GeneratorRect Viewport{};

    bool operator==(const GeneratorLayout&) const = default;
};

GeneratorLayout ComputeGeneratorLayout(
    float clientWidth,
    float clientHeight,
    float menuBarHeight,
    float statusBarHeight,
    float panelWidthPx,
    bool uiVisible);

struct GeneratorViewActions
{
    std::uint32_t Flags = 0;
    std::optional<RenderSettings> RenderSettings;
    std::optional<GenerationSettings> GenerationSettings;
    std::optional<EulerDegrees> Rotation;
    std::optional<ApplicationSettings> ApplicationSettings;
    std::optional<ExportDefaults> ExportOptions;
    std::optional<std::filesystem::path> LoadCatalogPath;

    void Clear() noexcept;
};

class ImGuiGeneratorView final
{
public:
    explicit ImGuiGeneratorView(
        GeneratorFonts fonts,
        const std::filesystem::path& bundledCatalogPath = {});

    GeneratorViewTab ActiveTab() const noexcept;
    void SelectTab(GeneratorViewTab tab) noexcept;

    float PanelWidth() const noexcept;
    void SetPanelWidth(float widthPx) noexcept;

    void RequestSaveOverwritePrompt();
    void SetExternalError(const Error& error);
    GeneratorRect LastViewportRect() const noexcept;

    void Draw(
        const GeneratorViewState& state,
        const RenderStatistics& stats,
        GeneratorViewActions& actions);

private:
    GeneratorFonts Fonts_{};
    std::filesystem::path BundledCatalogPath_;
    GeneratorViewTab ActiveTab_ = GeneratorViewTab::Starfield;
    bool TabSelectPending_ = true;
    float PanelWidthPx_ = SettingsPanelDefaultWidthPx;
    float MenuBarHeightActual_ = MenuBarHeightPx;

    bool ShowUnlockConfirm_ = false;
    bool ShowDeleteConfirm_ = false;
    bool ShowOverwriteConfirm_ = false;
    bool ShowAbout_ = false;
    bool ShowLicenses_ = false;
    std::optional<Error> ViewError_;
    int SelectedCatalogIndex_ = -1;

    GeneratorRect LastViewportRect_{0.0F, 28.0F, 1220.0F, 876.0F};

    std::string ActiveToastKey_;
    double ToastStartTime_ = -1.0;
    std::string ScratchA_;
    std::string ScratchB_;
    std::string ScratchC_;
    std::string PathScratch_;
    std::string StatusScratch_;

    void DrawMenuBar(const GeneratorViewState& state, GeneratorViewActions& actions);
    void DrawStatusBar(const GeneratorViewState& state, const GeneratorRect& rect, float statusHeight);
    void DrawSettingsPanel(const GeneratorViewState& state, const RenderStatistics& stats, const GeneratorLayout& layout, GeneratorViewActions& actions);
    void DrawStarfieldTab(const GeneratorViewState& state, GeneratorViewActions& actions);
    void DrawExportTab(const GeneratorViewState& state, GeneratorViewActions& actions);
    void DrawPerformanceTab(const GeneratorViewState& state, const RenderStatistics& stats, GeneratorViewActions& actions);
    void DrawModals(const GeneratorViewState& state, const GeneratorLayout& layout, GeneratorViewActions& actions);
    void DrawToast(const GeneratorViewState& state, const GeneratorLayout& layout);
    void DrawSectionHeading(const char* stringId, float fontSizeBaseUnscaled) const;
};
}
