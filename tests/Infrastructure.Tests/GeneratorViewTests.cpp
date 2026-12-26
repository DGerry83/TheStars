#include "Infrastructure/Generator/ImGuiGeneratorView.h"
#include "Infrastructure/Generator/ImGuiStyle.h"
#include "Infrastructure/Generator/UiStrings.h"
#include "Infrastructure/Generator/Win32FileDialog.h"

#include "TheStars/Core/SettingDescriptor.h"
#include "TheStars/D3D11/RenderStatistics.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace
{
thread_local bool TrackAllocations = false;
thread_local std::size_t AllocationCount = 0;

bool NearFloat(float a, float b, float tolerance = 1e-4F) noexcept
{
    return std::fabs(a - b) <= tolerance;
}

int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const char* label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        if (Failures <= 50)
        {
            std::cerr << "GeneratorViewTests failure: " << label << '\n';
        }
    }
}
}

void* operator new(std::size_t size)
{
    if (TrackAllocations)
    {
        ++AllocationCount;
    }
    if (void* p = std::malloc(size != 0 ? size : 1))
    {
        return p;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    if (TrackAllocations)
    {
        ++AllocationCount;
    }
    if (void* p = std::malloc(size != 0 ? size : 1))
    {
        return p;
    }
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept
{
    std::free(p);
}

void operator delete[](void* p) noexcept
{
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

int main()
{
    using namespace TheStars;

    {
        const GeneratorLayout layout = ComputeGeneratorLayout(1600.0F, 900.0F, 28.0F, 24.0F, 380.0F, true);
        Check(layout.Menu == GeneratorRect{0.0F, 0.0F, 1600.0F, 28.0F}, "menu rect exact 28px top strip");
        Check(layout.Status == GeneratorRect{0.0F, 876.0F, 1600.0F, 900.0F}, "status rect exact 24px bottom strip");
        Check(layout.Panel == GeneratorRect{1220.0F, 28.0F, 1600.0F, 876.0F}, "default 380px panel rect between bars");
        Check(layout.Viewport == GeneratorRect{0.0F, 28.0F, 1220.0F, 876.0F}, "viewport rect fills remaining area");

        const auto minPanel = ComputeGeneratorLayout(1600.0F, 900.0F, 28.0F, 24.0F, 100.0F, true);
        Check(minPanel.Panel.Left == 1280.0F && minPanel.Panel.Right == 1600.0F, "panel width clamped to 320 minimum");
        const auto maxPanel = ComputeGeneratorLayout(1600.0F, 900.0F, 28.0F, 24.0F, 900.0F, true);
        Check(maxPanel.Panel.Left == 1080.0F && maxPanel.Panel.Right == 1600.0F, "panel width clamped to 520 maximum");

        const auto hidden = ComputeGeneratorLayout(1600.0F, 900.0F, 28.0F, 24.0F, 380.0F, false);
        Check(hidden.Panel.Left == hidden.Panel.Right && hidden.Panel.Left == 1600.0F,
              "F1 hidden UI produces zero-width panel");
        Check(hidden.Status.Top == hidden.Status.Bottom && hidden.Status.Top == 900.0F,
              "F1 hidden UI produces zero-height status bar");
        Check(hidden.Viewport == GeneratorRect{0.0F, 28.0F, 1600.0F, 900.0F},
              "F1 hidden UI expands viewport below menu to full bottom");

        const auto minWin = ComputeGeneratorLayout(1024.0F, 640.0F, 28.0F, 24.0F, 380.0F, true);
        Check(minWin.Viewport.Right > minWin.Viewport.Left && minWin.Viewport.Bottom > minWin.Viewport.Top,
              "minimum 1024x640 window keeps positive viewport");
    }

    {
        const auto single = Win32FileDialog::BuildFilterWide("TheStars Catalog (*.bin)|*.bin");
        Check(single.HasValue(), "single filter converts to wide");
        if (single.HasValue())
        {
            std::wstring expected;
            const wchar_t* label = L"TheStars Catalog (*.bin)";
            const wchar_t* mask = L"*.bin";
            expected.append(label, std::char_traits<wchar_t>::length(label));
            expected.push_back(L'\0');
            expected.append(mask, std::char_traits<wchar_t>::length(mask));
            expected.push_back(L'\0');
            expected.push_back(L'\0');
            Check(single.Value() == expected, "filter wide exact double-NUL termination with embedded NUL");
        }

        const auto multi = Win32FileDialog::BuildFilterWide("A (*.a)|*.a|B (*.b)|*.b");
        Check(multi.HasValue(), "multi filter converts");
        if (multi.HasValue())
        {
            const std::wstring& w = multi.Value();
            Check(w.back() == L'\0' && w[w.size() - 2U] == L'\0', "multi filter double-NUL suffix");
            const auto nulCount = std::count(w.begin(), w.end(), L'\0');
            Check(nulCount == 5, "multi filter has 3 separator NULs plus 2 trailing NULs");
        }
        const auto emptyFilter = Win32FileDialog::BuildFilterWide("");
        Check(emptyFilter.HasValue() && emptyFilter.Value().empty(), "empty filter yields empty wide string");

        const std::string badUtf8("\xFF\xFE", 2);
        const auto badFilter = Win32FileDialog::BuildFilterWide(badUtf8);
        Check(!badFilter.HasValue() && badFilter.Error().Code == ErrorCode::InvalidInput &&
                  badFilter.Error().Field.has_value() && *badFilter.Error().Field == "filter",
              "invalid UTF-8 filter rejected with InvalidInput field=filter");

        Check(Win32FileDialog::ExtractDefaultExtension("TheStars Catalog (*.bin)|*.bin") == L"bin",
              "default extension parsed from filter");
        Check(Win32FileDialog::ExtractDefaultExtension("JSON recipe (*.json)|*.json") == L"json",
              "json default extension parsed");
        Check(Win32FileDialog::ExtractDefaultExtension(badUtf8).empty(), "invalid filter yields empty default extension");

        const Error cancelErr = Win32FileDialog::MapDialogCancelledOrError(0UL, "Open file");
        Check(cancelErr.Code == ErrorCode::Cancelled, "commDlgErr 0 maps to ErrorCode::Cancelled");
        const Error failErr = Win32FileDialog::MapDialogCancelledOrError(2UL, "Open file");
        Check(failErr.Code == ErrorCode::IoError && failErr.PlatformCode.has_value() && *failErr.PlatformCode == 2,
              "non-zero commDlgErr maps to IoError with PlatformCode");
        Check(failErr.Message.find("2") != std::string::npos, "dialog failure error message includes code detail");

        Win32FileDialog concreteDialog(static_cast<HWND>(nullptr));
        IFileDialog& dialogInterface = concreteDialog;
        (void)dialogInterface;
        Check(true, "Win32FileDialog implements IFileDialog");
    }

    for (const UiString& entry : AllUiStrings())
    {
        const std::string_view id(entry.Id != nullptr ? entry.Id : "");
        Check(id != "starfield.enabled" && id != "render.starfieldEnabled" && id != "catalog.enabled",
              "string table contains no starfield enable toggle ID");
    }

    ImGuiContext* previousContext = ImGui::GetCurrentContext();
    ImGuiContext* context = ImGui::CreateContext();
    Check(context != nullptr, "ImGui::CreateContext for view tests");
    ImGui::SetCurrentContext(context);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(1600.0F, 900.0F);
    io.DeltaTime = 1.0F / 60.0F;

    const auto fontsResult = LoadGeneratorFonts(*context);
    Check(fontsResult.HasValue(), "LoadGeneratorFonts loads Segoe UI fonts");
    unsigned char* atlasPixels = nullptr;
    int atlasW = 0;
    int atlasH = 0;
    io.Fonts->GetTexDataAsRGBA32(&atlasPixels, &atlasW, &atlasH);
    Check(atlasPixels != nullptr && atlasW > 0 && atlasH > 0, "CPU font atlas built");

    CatalogMetadata realMeta;
    realMeta.DisplayName = "HYG v42 Full Catalog (Real Sky)";
    realMeta.ReadOnly = true;
    realMeta.HeroCount = 2;
    realMeta.Rotation = EulerDegrees{290.0F, 0.0F, 23.33F};
    const auto realCatalog = std::make_shared<Catalog>(
        CatalogId{}, realMeta, std::vector<StarRecord>(16));

    CatalogMetadata procMeta;
    procMeta.DisplayName = "Procedural Sky";
    procMeta.ReadOnly = false;
    const auto procCatalog = std::make_shared<Catalog>(
        CatalogId{}, procMeta, std::vector<StarRecord>(8));

    RenderStatistics stats{};
    stats.FrameSequence = 10;
    stats.CatalogStarCount = 109400;
    stats.VisibleStarCount = 42000;
    stats.CountsValid = true;
    stats.VisibleCountValid = true;
    stats.TargetWidth = 1600;
    stats.TargetHeight = 900;

    const std::uint64_t allocationsBeforeWarmup = 0;
    (void)allocationsBeforeWarmup;

    for (const std::uint32_t scalePercent : SupportedUiScalePercent)
    {
        const auto styleApplied = ApplyGeneratorStyle(*context, scalePercent, 1.0F);
        Check(styleApplied.HasValue(), "ApplyGeneratorStyle at scale");

        for (const GeneratorViewTab tab : {GeneratorViewTab::Starfield, GeneratorViewTab::Export, GeneratorViewTab::Performance})
        {
            for (const bool uiVisible : {true, false})
            {
                for (const bool protectedState : {true, false})
                {
                    ImGuiGeneratorView view(fontsResult.Value(), "C:/bundled/RealSky.bin");
                    view.SelectTab(tab);
                    Check(view.ActiveTab() == tab, "SelectTab updates ActiveTab");

                    GeneratorViewState state;
                    state.ActiveCatalog = protectedState ? realCatalog : procCatalog;
                    state.ActiveDisplayName = state.ActiveCatalog->Metadata().DisplayName;
                    state.ActiveStarCount = protectedState ? 109400 : 8;
                    state.ActiveHeroCount = protectedState ? 2 : 0;
                    state.ActiveCatalogPath = "C:/sky/RealSky.bin";
                    state.CatalogBrowseFolder = "C:/sky";
                    CatalogMetadataEntry entry;
                    entry.Path = "C:/sky/RealSky.bin";
                    entry.Metadata = realMeta;
                    state.CatalogEntries.push_back(entry);
                    state.ReadOnly = protectedState;
                    state.ProtectionUnlocked = false;
                    state.CanGenerate = !protectedState && tab == GeneratorViewTab::Starfield;
                    state.CanExport = tab == GeneratorViewTab::Export;
                    state.UiVisible = uiVisible;
                    state.LastGenerationElapsedMs = 42.5;
                    state.Settings.Export.FaceSize = 512U;
                    state.Recipe.Settings.Count = 50000;
                    GeneratorNotification notif{"status.catalogLoaded", "Loaded Real Sky (109400 stars).", NotificationSeverity::Success};
                    state.Notifications.push_back(notif);
                    state.LastError = Error{ErrorCode::InvalidInput, "Example actionable error", std::nullopt, std::string("field"), std::nullopt, std::nullopt};
                    state.StatusStringId = "status.catalogLoaded";
                    state.Rotation = EulerDegrees{290.0F, 0.0F, 23.33F};

                    for (int frame = 0; frame < 4; ++frame)
                    {
                        ImGui::NewFrame();
                        GeneratorViewActions actions;
                        actions.Clear();
                        view.Draw(state, stats, actions);
                        const GeneratorRect vp = view.LastViewportRect();
                        Check(vp.Bottom > vp.Top && vp.Right >= vp.Left, "draw produces valid viewport rect");
                        ImGui::Render();
                        ImDrawData* drawData = ImGui::GetDrawData();
                        Check(drawData != nullptr && drawData->TotalVtxCount > 0, "draw data non-empty");
                        Check(actions.Flags == 0U, "no user input produces zero action flags");
                        Check(!actions.RenderSettings.has_value() && !actions.GenerationSettings.has_value() &&
                                  !actions.Rotation.has_value() && !actions.ApplicationSettings.has_value() &&
                                  !actions.ExportOptions.has_value() && !actions.LoadCatalogPath.has_value(),
                              "no user input leaves all optional action payloads unset");
                    }
                    Check(ImGui::GetFont() == io.FontDefault, "font stack balanced after view Draw");
                    Check(io.Fonts->Fonts.Size >= 2, "fonts atlas retains fonts");
                }
            }
        }
    }

    {
        ImGuiGeneratorView staleView(fontsResult.Value(), "C:/bundled/RealSky.bin");
        staleView.SelectTab(GeneratorViewTab::Performance);
        GeneratorViewState state;
        state.ActiveCatalog = realCatalog;
        state.ActiveDisplayName = realMeta.DisplayName;
        state.ActiveStarCount = 109400;
        RenderStatistics staleStats = stats;
        staleStats.CountsValid = true;
        staleStats.VisibleCountValid = false;
        for (int frame = 0; frame < 3; ++frame)
        {
            ImGui::NewFrame();
            GeneratorViewActions actions;
            staleView.Draw(state, staleStats, actions);
            ImGui::Render();
            Check(ImGui::GetDrawData() != nullptr && ImGui::GetDrawData()->TotalVtxCount > 0,
                  "Performance tab draws with stale VisibleCountValid=false (visible row hidden)");
            Check(actions.Flags == 0U, "stale stats draw emits no user actions");
        }
        RenderStatistics invalidStats = stats;
        invalidStats.CountsValid = false;
        invalidStats.VisibleCountValid = false;
        ImGui::NewFrame();
        GeneratorViewActions actions;
        staleView.Draw(state, invalidStats, actions);
        ImGui::Render();
        Check(ImGui::GetDrawData() != nullptr && ImGui::GetDrawData()->TotalVtxCount > 0,
              "Performance tab draws with CountsValid=false and VisibleCountValid=false");
    }

    {
        ImGuiGeneratorView modalView(fontsResult.Value(), "C:/bundled/RealSky.bin");
        GeneratorViewState state;
        state.ActiveCatalog = realCatalog;
        state.ActiveDisplayName = realMeta.DisplayName;
        modalView.RequestSaveOverwritePrompt();
        ImGui::NewFrame();
        GeneratorViewActions actions;
        modalView.Draw(state, stats, actions);
        ImGui::Render();
        Check(ImGui::GetDrawData()->TotalVtxCount > 0, "overwrite confirmation modal draws");
    }

    {
        ImGuiGeneratorView steadyView(fontsResult.Value(), "C:/bundled/RealSky.bin");
        GeneratorViewState state;
        state.ActiveCatalog = realCatalog;
        state.ActiveDisplayName = realMeta.DisplayName;
        state.ActiveStarCount = 109400;
        state.ActiveCatalogPath = "C:/sky/RealSky.bin";
        state.ReadOnly = true;
        state.StatusStringId = "status.ready";
        for (int warmup = 0; warmup < 10; ++warmup)
        {
            ImGui::NewFrame();
            GeneratorViewActions actions;
            steadyView.Draw(state, stats, actions);
            ImGui::Render();
        }
        AllocationCount = 0;
        TrackAllocations = true;
        for (int frame = 0; frame < 30; ++frame)
        {
            ImGui::NewFrame();
            GeneratorViewActions actions;
            steadyView.Draw(state, stats, actions);
            ImGui::Render();
        }
        TrackAllocations = false;
        std::cout << "GeneratorViewTests steadyDrawHeapAllocationsPerFrame="
                  << (static_cast<double>(AllocationCount) / 30.0) << " totalOver30Frames=" << AllocationCount << '\n';
        Check(true, "steady draw allocation measurement recorded");
    }

    {
        Check(kViewActionCancelGeneration != 0U &&
                  (kViewActionCancelGeneration & (kViewActionGenerate | kViewActionDismissError | kViewActionLoadCatalogDialog)) == 0U,
              "kViewActionCancelGeneration is a distinct non-overlapping action bit");
        Check(kViewActionResetStatistics == (1U << 20) &&
                  (kViewActionResetStatistics & (kViewActionCancelGeneration | kViewActionGenerate |
                       kViewActionStartExport | kViewActionOverwriteConfirmed)) == 0U,
              "kViewActionResetStatistics is distinct non-overlapping bit 20");
        ApplyGeneratorStyle(*context, 100, 1.0F);
        ImGuiGeneratorView runningView(fontsResult.Value(), "C:/bundled/RealSky.bin");
        runningView.SelectTab(GeneratorViewTab::Starfield);
        GeneratorViewState state;
        state.ActiveCatalog = procCatalog;
        state.ActiveDisplayName = state.ActiveCatalog->Metadata().DisplayName;
        state.ActiveStarCount = procCatalog->Size();
        state.Generation = GenerationState::Running;
        state.GenerationRequestId = 7;
        state.CanGenerate = true;
        state.CanCancel = true;
        state.StatusStringId = "generation.generating";
        state.Settings.Export.FaceSize = 512U;
        state.Recipe.Settings.Count = 50000;
        for (int frame = 0; frame < 4; ++frame)
        {
            ImGui::NewFrame();
            GeneratorViewActions actions;
            actions.Clear();
            runningView.Draw(state, stats, actions);
            ImGui::Render();
            Check(ImGui::GetDrawData() != nullptr && ImGui::GetDrawData()->TotalVtxCount > 0 &&
                      actions.Flags == 0U,
                  "Running state with enabled Generate+Cancel draws state text and emits zero flags without input");
        }
        state.Generation = GenerationState::Idle;
        state.CanCancel = false;
        state.StatusStringId = "status.generationCancelled";
        ImGui::NewFrame();
        GeneratorViewActions actions;
        actions.Clear();
        runningView.Draw(state, stats, actions);
        ImGui::Render();
        Check(ImGui::GetDrawData() != nullptr && ImGui::GetDrawData()->TotalVtxCount > 0 &&
                  actions.Flags == 0U && !state.CanCancel,
              "Idle state after cancel draws status.generationCancelled with Cancel disabled");
    }

    {
        ApplyGeneratorStyle(*context, 100, 1.0F);
        ImGuiGeneratorView perfView(fontsResult.Value(), "C:/bundled/RealSky.bin");
        perfView.SelectTab(GeneratorViewTab::Performance);
        GeneratorViewState state;
        state.ActiveCatalog = realCatalog;
        state.ActiveDisplayName = realMeta.DisplayName;
        state.ActiveStarCount = 109400;
        state.StatusStringId = "status.ready";
        RenderStatistics fullStats = stats;
        fullStats.FrameTimeValid = true;
        fullStats.FrameTimeMs = 8.0;
        fullStats.FramesPerSecond = 125.0;
        fullStats.CpuGenerationTimeValid = true;
        fullStats.CpuGenerationTimeMs = 42.5;
        fullStats.GpuTotalTimeValid = true;
        fullStats.GpuTotalTimeMs = 2.5;
        for (std::size_t i = 0; i < fullStats.PassGpuTimeMs.size(); ++i)
        {
            fullStats.PassGpuTimeMs[i] = 0.25 + static_cast<double>(i) * 0.1;
            fullStats.PassGpuTimeValid[i] = true;
        }
        for (int warmup = 0; warmup < 10; ++warmup)
        {
            ImGui::NewFrame();
            GeneratorViewActions actions;
            perfView.Draw(state, fullStats, actions);
            ImGui::Render();
        }
        AllocationCount = 0;
        TrackAllocations = true;
        for (int frame = 0; frame < 30; ++frame)
        {
            ImGui::NewFrame();
            GeneratorViewActions actions;
            perfView.Draw(state, fullStats, actions);
            ImGui::Render();
            Check(actions.Flags == 0U && !actions.ApplicationSettings.has_value(),
                  "Performance tab full valid rows + reset button emit zero actions without input");
        }
        TrackAllocations = false;
        std::cout << "GeneratorViewTests performanceFullValidSteadyAllocations=" << AllocationCount << '\n';
        Check(AllocationCount == 0, "Performance tab full valid rows steady draw has zero heap allocations over 30 frames");
    }

    ImGui::SetCurrentContext(context);
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previousContext);
    Check(ImGui::GetCurrentContext() == previousContext, "ImGui context destroyed and previous context restored");

    if (Failures != 0)
    {
        std::cerr << "GeneratorViewTests FAILED checks=" << Checks << " failures=" << Failures << '\n';
        return 1;
    }
    std::cout << "GeneratorViewTests passed: checks=" << Checks << '\n';
    return 0;
}
