#include "Infrastructure/Generator/ImGuiStyle.h"
#include "Infrastructure/Generator/UiStrings.h"
#include "TheStars/Core/SettingDescriptor.h"

#include "AppConfig.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace
{
using namespace TheStars;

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
            std::cerr << "UiContractTests failure: " << label << '\n';
        }
    }
}

bool NearFloat(float a, float b, float tolerance = 1e-5F) noexcept
{
    return std::fabs(a - b) <= tolerance;
}

bool NearVec2(const ImVec2& a, const ImVec2& b, float tolerance = 1e-5F) noexcept
{
    return NearFloat(a.x, b.x, tolerance) && NearFloat(a.y, b.y, tolerance);
}

bool NearVec4(const ImVec4& a, const ImVec4& b, float tolerance = 1e-6F) noexcept
{
    return NearFloat(a.x, b.x, tolerance) &&
           NearFloat(a.y, b.y, tolerance) &&
           NearFloat(a.z, b.z, tolerance) &&
           NearFloat(a.w, b.w, tolerance);
}

constexpr UiString kExpectedStrings[] = {
    {"app.title", "TheStars Generator"},
    {"menu.file", "File"},
    {"menu.view", "View"},
    {"menu.export", "Export"},
    {"menu.help", "Help"},
    {"file.loadCatalog", "Load Catalog..."},
    {"file.saveCatalog", "Save Catalog"},
    {"file.saveCatalogAs", "Save Catalog As..."},
    {"file.loadRecipe", "Load Generation Recipe..."},
    {"file.saveRecipe", "Save Generation Recipe..."},
    {"file.exit", "Exit"},
    {"view.showUi", "Show UI"},
    {"view.resetView", "Reset View"},
    {"export.open", "Export Cubemap Faces..."},
    {"help.documentation", "Documentation"},
    {"help.about", "About TheStars"},
    {"tab.starfield", "Starfield"},
    {"tab.export", "Export"},
    {"tab.performance", "Performance"},
    {"section.catalog", "Star Catalog"},
    {"catalog.active", "Active Catalog"},
    {"catalog.none", "(None)"},
    {"catalog.readOnly", "Read-Only Protection"},
    {"catalog.readOnlyPrefix", "[RO] "},
    {"catalog.save", "Save"},
    {"catalog.new", "New"},
    {"catalog.saveAs", "Save As..."},
    {"catalog.openFolder", "Open Folder"},
    {"catalog.delete", "Delete Catalog"},
    {"catalog.saveAsTitle", "Save Catalog As"},
    {"catalog.fileName", "Filename"},
    {"catalog.displayName", "Display Name"},
    {"catalog.defaultFileName", "MyStarfield"},
    {"catalog.defaultDisplayName", "My Starfield"},
    {"catalog.load", "Load"},
    {"catalog.cancel", "Cancel"},
    {"catalog.unlock", "Unlock for Editing"},
    {"section.rendering", "RENDERING"},
    {"render.exposure", "Exposure"},
    {"render.exposureTip", "Exposure in EV stops."},
    {"render.starSoftness", "Star Softness"},
    {"render.starSoftnessTip", "Gaussian angular sigma in arcminutes, or legacy sigma in pixels."},
    {"render.starSizeMode", "Star Size Mode"},
    {"render.sizeAngular", "Angular (arcminutes)"},
    {"render.sizeLegacy", "Legacy (pixels)"},
    {"render.bloomThreshold", "Bloom Threshold"},
    {"render.bloomThresholdTip", "HDR values above this threshold contribute to bloom."},
    {"render.bloomIntensity", "Bloom Intensity"},
    {"render.bloomIntensityTip", "Bloom contribution strength."},
    {"render.bloomMode", "Bloom Mode"},
    {"render.bloomClassic", "Classic (Spiky)"},
    {"render.bloomSoft", "Soft HDR"},
    {"render.toneMapping", "Tonemapping"},
    {"render.off", "Off"},
    {"render.aces", "ACES"},
    {"render.outputTransform", "Output Transform"},
    {"render.linear", "Linear"},
    {"render.srgb", "sRGB"},
    {"render.extinction", "Atmospheric Extinction Preview"},
    {"render.extinctionTip", "Manual preview multiplier; no atmosphere is simulated. Off disables the effect."},
    {"render.dimming", "Glare / Planetary Dimming Preview"},
    {"render.dimmingTip", "Manual preview multiplier; no sun or planet is simulated. Off disables the effect."},
    {"section.catalogRotation", "CATALOG ROTATION"},
    {"render.rotationX", "Rotation X (Tilt)"},
    {"render.rotationY", "Rotation Y (Yaw)"},
    {"render.rotationZ", "Rotation Z (Roll)"},
    {"render.rotationTip", "Align catalog directions with the renderer's coordinate system."},
    {"section.mainGeneration", "MAIN GENERATION"},
    {"generation.seed", "Catalog Seed"},
    {"generation.seedTip", "Random seed for deterministic star placement."},
    {"generation.randomizeSeed", "Randomize Seed"},
    {"generation.size", "Catalog Size"},
    {"generation.sizeTip", "Number of stars to generate."},
    {"generation.minMagnitude", "Min Magnitude"},
    {"generation.maxMagnitude", "Max Magnitude"},
    {"generation.magnitudeTip", "Apparent visual magnitude; lower values are brighter."},
    {"generation.heroCount", "Hero Star Count"},
    {"generation.heroCountTip", "Number of prominent bright stars."},
    {"generation.mainSequence", "Main Sequence Strength"},
    {"generation.mainSequenceTip", "0.0=Unconstrained, 1.0=Strict magnitude/temperature correlation."},
    {"generation.redGiant", "Red Giant Frequency"},
    {"generation.redGiantTip", "Frequency of red-giant stars from 0 (none) to 1 (maximum)."},
    {"generation.colorSaturation", "Color Saturation"},
    {"generation.colorSaturationTip", "0.5=Realistic, 1.0=Natural, 2.0=Vivid, 4.0=Hyper-saturated."},
    {"generation.generate", "Generate Catalog"},
    {"generation.generating", "Generating..."},
    {"generation.cancel", "Cancel"},
    {"section.advancedGeneration", "ADVANCED GENERATION"},
    {"generation.magnitudeBias", "Brightness Distribution"},
    {"generation.magnitudeBiasTip", "Controls the distribution of apparent visual magnitudes."},
    {"generation.populationBias", "Stellar Population"},
    {"generation.populationBiasTip", "Shift toward older/red or younger/blue stars."},
    {"generation.clustering", "Star Clustering"},
    {"generation.clusteringTip", "Strength of hierarchical spatial clustering."},
    {"section.galacticStructure", "GALACTIC STRUCTURE"},
    {"generation.discFlatness", "Disc Flatness"},
    {"generation.discFalloff", "Disc Falloff"},
    {"generation.bandBoost", "Band Boost"},
    {"generation.bandSharpness", "Band Sharpness"},
    {"generation.bulgeIntensity", "Bulge Intensity"},
    {"generation.bulgeWidth", "Bulge Width"},
    {"generation.bulgeHeight", "Bulge Height"},
    {"generation.bulgeSoftness", "Bulge Softness"},
    {"generation.bulgeNoiseScale", "Bulge Noise Scale"},
    {"generation.bulgeNoiseStrength", "Bulge Noise Strength"},
    {"generation.galacticTip", "Controls deterministic galactic distribution and shape."},
    {"export.title", "Export Cubemap"},
    {"export.outputFolder", "Output Folder"},
    {"export.faceSize", "Face Size"},
    {"export.fileFormat", "File Format"},
    {"export.png", "PNG"},
    {"export.includeRecipe", "Include Generation Recipe"},
    {"export.settings", "Export Settings"},
    {"export.start", "Export Cubemap"},
    {"export.exporting", "Exporting..."},
    {"performance.cpuGeneration", "CPU Generation"},
    {"performance.frameTime", "Frame Time"},
    {"performance.gpuTotal", "GPU Total"},
    {"performance.starSplat", "Star Splat"},
    {"performance.bloomPrefilter", "Bloom Prefilter"},
    {"performance.horizontalBlur", "Horizontal Blur"},
    {"performance.verticalBlur", "Vertical Blur"},
    {"performance.upscale", "Upscale"},
    {"performance.composite", "Composite"},
    {"performance.catalogStars", "Catalog Stars"},
    {"performance.visibleStars", "Visible Stars"},
    {"performance.resolution", "Resolution"},
    {"performance.fps", "Frames Per Second"},
    {"performance.gpuTimings", "GPU Timings"},
    {"performance.reset", "Reset Statistics"},
    {"settings.vsync", "Vsync"},
    {"settings.uiScale", "UI Scale"},
    {"about.title", "About TheStars"},
    {"about.version", "Version {version}"},
    {"about.projectLink", "Project repository"},
    {"about.licenses", "View licenses and attribution"},
    {"converter.description", "Convert an HYG v42 CSV file to a TheStars STRC catalog."},
    {"converter.input", "Input HYG v42 CSV path."},
    {"converter.output", "Output catalog path."},
    {"converter.name", "Catalog display name."},
    {"converter.limit", "Keep only the brightest N stars; 0 keeps all valid stars."},
    {"converter.strict", "Fail on the first invalid input row."},
    {"converter.overwrite", "Replace an existing output file."},
    {"validator.description", "Validate a TheStars or legacy STRC catalog."},
    {"validator.input", "Input catalog path."},
    {"status.ready", "Ready"},
    {"status.noCatalog", "No catalog loaded"},
    {"status.emptyCatalog", "Empty catalog"},
    {"status.loadingCatalog", "Loading catalog..."},
    {"status.savingCatalog", "Saving catalog..."},
    {"status.generationPending", "Generation settings changed. Generate to apply them."},
    {"status.catalogLoaded", "Loaded {name} ({count} stars)."},
    {"status.catalogSaved", "Catalog saved to {path}."},
    {"status.recipeSaved", "Generation recipe saved to {path}."},
    {"status.generationComplete", "Generated {count} stars in {milliseconds} ms."},
    {"status.generationCancelled", "Generation cancelled."},
    {"status.exportProgress", "Exporting face {current} of 6: {face}."},
    {"status.exportComplete", "Exported six cubemap faces to {path}."},
    {"confirm.unlock", "Unlock {name} for editing? Changes affect the saved catalog only when you save."},
    {"confirm.delete", "Delete {name}? This permanently deletes the catalog file."},
    {"confirm.overwrite", "Overwrite existing files?"},
    {"common.overwrite", "Overwrite"},
    {"common.cancel", "Cancel"},
    {"error.invalidSettings", "Invalid settings: {details}"},
    {"error.csvRow", "CSV row {line}: {error}"},
    {"error.csvEmpty", "No valid stars were found in {path}."},
    {"error.unsupportedCatalog", "Unsupported catalog version {version} in {path}."},
    {"error.malformedCatalog", "Catalog {path} is malformed or truncated: {error}"},
    {"error.catalogLoad", "Failed to load catalog {path}: {error}"},
    {"error.catalogSave", "Failed to save catalog {path}: {error}"},
    {"error.recipeLoad", "Failed to load generation recipe {path}: {error}"},
    {"error.recipeSave", "Failed to save generation recipe {path}: {error}"},
    {"error.settings", "Settings could not be read or saved: {error}"},
    {"error.realSkyMissing", "The bundled real-sky catalog is missing. Restore assets/catalogs/RealSky.bin or create a procedural catalog."},
    {"error.exportInvalid", "Export cannot start: {details}"},
    {"error.exportFailed", "Export failed for face {face}: {error}"},
    {"error.deviceRemoved", "The graphics device was removed. Recreate the renderer before continuing."},
    {"error.recreateRenderer", "Recreate Renderer"},
    {"common.retry", "Retry"},
    {"cli.conversionSummary", "Converted {accepted} stars; skipped {rejected} rows."},
    {"cli.catalogWritten", "Wrote {path} ({count} stars)."},
    {"cli.validationPassed", "Validation passed: {path} ({count} stars)."},
    {"cli.validationFailed", "Validation failed: {path}: {error}"},
    {"cli.outputExists", "Output exists: {path}. Use --overwrite to replace it."},
};

std::string ToLowerAscii(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
        if (ch >= 'A' && ch <= 'Z')
        {
            return static_cast<char>(ch - 'A' + 'a');
        }
        return static_cast<char>(ch);
    });
    return result;
}

bool HasStarfieldToggleOption(const UiString& entry)
{
    const std::string idLower = ToLowerAscii(entry.Id);
    const std::string textLower = ToLowerAscii(entry.Text);
    const bool mentionsStarfield = idLower.find("starfield") != std::string::npos ||
                                   textLower.find("starfield") != std::string::npos;
    const bool mentionsToggle = textLower.find("enable") != std::string::npos ||
                                textLower.find("disable") != std::string::npos ||
                                idLower.find("enable") != std::string::npos ||
                                idLower.find("toggle") != std::string::npos;
    return mentionsStarfield && mentionsToggle;
}

void TestStringInventory()
{
    static_assert(UiStringCount == 184U);
    static_assert(std::size(kExpectedStrings) == UiStringCount);

    const std::span<const UiString> all = AllUiStrings();
    Check(all.size() == UiStringCount, "AllUiStrings returns 184 entries");
    Check(all.data() != nullptr, "AllUiStrings data pointer non-null");

    std::unordered_set<std::string_view> ids;
    ids.reserve(all.size());
    std::size_t duplicateIds = 0;
    std::size_t mismatchedRows = 0;
    std::size_t starfieldToggles = 0;

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const UiString& actual = all[i];
        const bool inserted = ids.insert(actual.Id).second;
        if (!inserted)
        {
            ++duplicateIds;
        }
        if (i < std::size(kExpectedStrings) &&
            (std::strcmp(actual.Id, kExpectedStrings[i].Id) != 0 ||
             std::strcmp(actual.Text, kExpectedStrings[i].Text) != 0))
        {
            ++mismatchedRows;
        }
        Check(std::strlen(actual.Id) > 0U, "string ID non-empty");
        Check(std::strlen(actual.Text) > 0U, "string text non-empty");
        const UiString* found = FindUiString(actual.Id);
        Check(found == &actual, "FindUiString returns canonical table entry for every ID");
        if (!HasStarfieldToggleOption(actual))
        {
            continue;
        }
        ++starfieldToggles;
    }

    Check(ids.size() == UiStringCount, "all string IDs unique");
    Check(duplicateIds == 0U, "zero duplicate string IDs");
    Check(mismatchedRows == 0U, "every ID and exact English text matches approved Section 7 table");
    Check(starfieldToggles == 0U, "zero starfield enable/disable strings");

    const UiString* readOnlyPrefix = FindUiString("catalog.readOnlyPrefix");
    Check(readOnlyPrefix != nullptr && std::strcmp(readOnlyPrefix->Text, "[RO] ") == 0,
          "catalog.readOnlyPrefix preserves exact single trailing space");
    const UiString* appTitle = FindUiString("app.title");
    Check(appTitle != nullptr && std::string_view(appTitle->Text) == ProductName,
          "app.title matches ProductName");

    Check(FindUiString("") == nullptr, "empty string ID lookup returns null");
    Check(FindUiString("app.title.extra") == nullptr, "prefix-suffixed unknown ID returns null");
    Check(FindUiString("starfield.enabled") == nullptr, "no starfield enable option ID");
    Check(FindUiString("starfield.toggle") == nullptr, "no starfield toggle option ID");

    const std::span<const SettingDescriptor> descriptors = AllSettingDescriptors();
    Check(descriptors.size() == 44U, "44 C05 setting descriptors present");
    std::size_t directResolved = 0;
    std::size_t emptyUiStringIds = 0;
    std::size_t exportFormatAliasCount = 0;
    for (const SettingDescriptor& descriptor : descriptors)
    {
        if (descriptor.UiStringId == nullptr || *descriptor.UiStringId == '\0')
        {
            ++emptyUiStringIds;
        }
        else if (std::strcmp(descriptor.UiStringId, "export.format") == 0)
        {
            ++exportFormatAliasCount;
        }
        else if (FindUiString(descriptor.UiStringId) != nullptr)
        {
            ++directResolved;
        }
    }
    Check(directResolved == 41U, "41 C05 descriptors directly reference Section 7 string IDs");
    Check(emptyUiStringIds == 2U, "2 internal C05 descriptors intentionally have empty UiStringId");
    Check(exportFormatAliasCount == 1U && FindUiString("export.fileFormat") != nullptr,
          "export.format descriptor maps to Section 7 export.fileFormat label (alias documented for C34)");
}

void TestConstantsAndPaletteTokens()
{
    Check(SupportedUiScalePercent == std::array<std::uint32_t, 4>{100U, 125U, 150U, 200U},
          "supported UI scale options exact 100/125/150/200");
    Check(DefaultUiScalePercent == 100U, "default UI scale 100%");
    Check(UiFontSizePx == 16.0F, "Segoe UI base font size 16px");
    Check(UiControlHeightPx == 28.0F, "control height 28px");
    Check(UiBaseSpacingPx == 8.0F, "base spacing 8px");
    Check(UiRoundingPx == 4.0F, "rounding 4px");
    Check(UiBorderThicknessPx == 1.0F, "border thickness 1px");
    Check(FocusOutlineThicknessPx == 1.0F, "focus outline token 1px");

    Check(MenuBarHeightPx == 28.0F, "top menu bar height token 28px");
    Check(StatusBarHeightPx == 24.0F, "bottom status bar height token 24px");
    Check(SettingsPanelDefaultWidthPx == 380.0F, "settings panel default width token 380px");
    Check(SettingsPanelMinWidthPx == 320.0F, "settings panel min width token 320px");
    Check(SettingsPanelMaxWidthPx == 520.0F, "settings panel max width token 520px");

    Check(HoverTransitionMs == 80U, "hover transition timing token 80ms");
    Check(ModalFadeMs == 100U, "modal fade timing token 100ms");
    Check(SuccessToastDurationMs == 5000U, "success toast timing token 5000ms");

    const ImVec4 transparent{0.0F, 0.0F, 0.0F, 0.0F};
    Check(NearVec4(UiPalette::Viewport, ImVec4(0.0F, 0.0F, 0.0F, 1.0F)), "Viewport #000000");
    Check(NearVec4(UiPalette::Panel, ImVec4(0x16 / 255.0F, 0x1A / 255.0F, 0x1F / 255.0F, 1.0F)), "Panel #161A1F");
    Check(NearVec4(UiPalette::Border, ImVec4(0x30 / 255.0F, 0x39 / 255.0F, 0x44 / 255.0F, 1.0F)), "Border #303944");
    Check(NearVec4(UiPalette::Widget, ImVec4(0x25 / 255.0F, 0x2B / 255.0F, 0x33 / 255.0F, 1.0F)), "Widget #252B33");
    Check(NearVec4(UiPalette::WidgetHover, ImVec4(0x35 / 255.0F, 0x40 / 255.0F, 0x4C / 255.0F, 1.0F)), "Hover #35404C");
    Check(NearVec4(UiPalette::WidgetActive, ImVec4(0x4A / 255.0F, 0x64 / 255.0F, 0x72 / 255.0F, 1.0F)), "Active #4A6472");
    Check(NearVec4(UiPalette::TextPrimary, ImVec4(0xE6 / 255.0F, 0xEA / 255.0F, 0xF0 / 255.0F, 1.0F)), "Primary text #E6EAF0");
    Check(NearVec4(UiPalette::TextMuted, ImVec4(0x9A / 255.0F, 0xA4 / 255.0F, 0xB2 / 255.0F, 1.0F)), "Muted text #9AA4B2");
    Check(NearVec4(UiPalette::Accent, ImVec4(0x9A / 255.0F, 0xCD / 255.0F, 0x32 / 255.0F, 1.0F)), "Section accent #9ACD32");
    Check(NearVec4(UiPalette::Warning, ImVec4(0xFF / 255.0F, 0xB4 / 255.0F, 0x54 / 255.0F, 1.0F)), "Warning #FFB454");
    Check(NearVec4(UiPalette::Error, ImVec4(0xFF / 255.0F, 0x6B / 255.0F, 0x6B / 255.0F, 1.0F)), "Error #FF6B6B");
    Check(NearVec4(UiPalette::Success, ImVec4(0x67 / 255.0F, 0xC5 / 255.0F, 0x87 / 255.0F, 1.0F)), "Success #67C587");
    Check(NearVec4(UiPalette::Focus, UiPalette::TextPrimary), "Focus #E6EAF0 matches TextPrimary");
    Check(transparent.w == 0.0F, "transparent baseline sanity");
}

bool SameGeometryAndPalette(const ImGuiStyle& a, const ImGuiStyle& b) noexcept
{
    if (!NearVec2(a.WindowPadding, b.WindowPadding, 0.0F) ||
        !NearVec2(a.FramePadding, b.FramePadding, 0.0F) ||
        !NearVec2(a.ItemSpacing, b.ItemSpacing, 0.0F) ||
        !NearVec2(a.ItemInnerSpacing, b.ItemInnerSpacing, 0.0F) ||
        !NearFloat(a.WindowRounding, b.WindowRounding, 0.0F) ||
        !NearFloat(a.FrameRounding, b.FrameRounding, 0.0F) ||
        !NearFloat(a.ChildRounding, b.ChildRounding, 0.0F) ||
        !NearFloat(a.PopupRounding, b.PopupRounding, 0.0F) ||
        !NearFloat(a.TabRounding, b.TabRounding, 0.0F) ||
        !NearFloat(a.GrabRounding, b.GrabRounding, 0.0F) ||
        !NearFloat(a.ScrollbarRounding, b.ScrollbarRounding, 0.0F) ||
        !NearFloat(a.FontSizeBase, b.FontSizeBase, 0.0F) ||
        !NearFloat(a.FontScaleMain, b.FontScaleMain, 0.0F) ||
        !NearFloat(a.FontScaleDpi, b.FontScaleDpi, 0.0F) ||
        !NearFloat(a.WindowBorderSize, b.WindowBorderSize, 0.0F) ||
        !NearFloat(a.FrameBorderSize, b.FrameBorderSize, 0.0F) ||
        !NearFloat(a._MainScale, b._MainScale, 0.0F))
    {
        return false;
    }
    for (int i = 0; i < ImGuiCol_COUNT; ++i)
    {
        if (!NearVec4(a.Colors[i], b.Colors[i], 0.0F))
        {
            return false;
        }
    }
    return true;
}

void TestStyleScalesAndPaletteMapping()
{
    const std::array<ImVec4, 13> allowedColors{
        UiPalette::Viewport,
        UiPalette::Panel,
        UiPalette::Border,
        UiPalette::Widget,
        UiPalette::WidgetHover,
        UiPalette::WidgetActive,
        UiPalette::TextPrimary,
        UiPalette::TextMuted,
        UiPalette::Accent,
        UiPalette::Warning,
        UiPalette::Focus,
        ImVec4(0.0F, 0.0F, 0.0F, 0.0F),
        ImVec4(0.0F, 0.0F, 0.0F, 0.5F)};

    for (const std::uint32_t scalePercent : SupportedUiScalePercent)
    {
        Check(IsSupportedUiScalePercent(scalePercent), "IsSupportedUiScalePercent true for supported scale");
        for (const float dpiScale : {1.0F, 1.25F, 1.5F, 2.0F})
        {
            const auto built = BuildGeneratorStyle(scalePercent, dpiScale);
            Check(built.HasValue(), "BuildGeneratorStyle succeeds for approved scale/dpi");
            if (!built.HasValue())
            {
                continue;
            }
            const ImGuiStyle& style = built.Value();
            const float uiFactor = static_cast<float>(scalePercent) / 100.0F;
            const float eff = uiFactor * dpiScale;

            Check(style.FontSizeBase == UiFontSizePx, "FontSizeBase 16px");
            Check(style.FontScaleMain == uiFactor, "FontScaleMain equals UI scale factor");
            Check(style.FontScaleDpi == dpiScale, "FontScaleDpi equals monitor DPI scale");
            Check(style._MainScale == 1.0F, "internal _MainScale stays 1 (no ScaleAllSizes drift)");
            Check(NearFloat(style.FontSizeBase * style.FontScaleMain * style.FontScaleDpi, UiFontSizePx * eff),
                  "unrounded font size equals 16*ui*dpi");
            Check(NearFloat(style.FramePadding.x, UiBaseSpacingPx * eff), "FramePadding.x scales 8px base");
            Check(NearFloat(style.FramePadding.y, 6.0F * eff), "FramePadding.y scales 6px base");
            Check(NearFloat(style.FontSizeBase * eff + style.FramePadding.y * 2.0F, UiControlHeightPx * eff),
                  "control height equals 28*effectiveScale");
            Check(NearVec2(style.ItemSpacing, ImVec2(8.0F * eff, 8.0F * eff)), "ItemSpacing scales 8px base unit");
            Check(NearVec2(style.WindowPadding, ImVec2(8.0F * eff, 8.0F * eff)), "WindowPadding scales 8px base unit");
            Check(NearFloat(style.WindowRounding, 4.0F * eff) && NearFloat(style.FrameRounding, 4.0F * eff),
                  "window/frame rounding scales 4px token");
            Check(NearFloat(style.ChildRounding, 4.0F * eff) && NearFloat(style.PopupRounding, 4.0F * eff) &&
                      NearFloat(style.TabRounding, 4.0F * eff) && NearFloat(style.GrabRounding, 4.0F * eff) &&
                      NearFloat(style.ScrollbarRounding, 4.0F * eff),
                  "child/popup/tab/grab/scrollbar rounding scales 4px token");
            Check(style.WindowBorderSize == 1.0F && style.FrameBorderSize == 1.0F &&
                      style.ChildBorderSize == 1.0F && style.PopupBorderSize == 1.0F &&
                      style.TabBorderSize == 1.0F,
                  "all border sizes remain physical 1px at every scale");

            Check(NearVec4(style.Colors[ImGuiCol_WindowBg], UiPalette::Panel), "WindowBg is opaque Panel color");
            Check(style.Colors[ImGuiCol_WindowBg].w == 1.0F && style.Colors[ImGuiCol_ChildBg].w == 1.0F &&
                      style.Colors[ImGuiCol_PopupBg].w == 1.0F,
                  "window/child/popup backgrounds opaque alpha 1");
            Check(NearVec4(style.Colors[ImGuiCol_Border], UiPalette::Border), "Border uses #303944");
            Check(style.Colors[ImGuiCol_BorderShadow].w == 0.0F, "BorderShadow alpha 0 (no glow)");
            Check(NearVec4(style.Colors[ImGuiCol_FrameBg], UiPalette::Widget) &&
                      NearVec4(style.Colors[ImGuiCol_Button], UiPalette::Widget),
                  "widget backgrounds #252B33");
            Check(NearVec4(style.Colors[ImGuiCol_FrameBgHovered], UiPalette::WidgetHover) &&
                      NearVec4(style.Colors[ImGuiCol_ButtonHovered], UiPalette::WidgetHover),
                  "hover colors #35404C");
            Check(NearVec4(style.Colors[ImGuiCol_FrameBgActive], UiPalette::WidgetActive) &&
                      NearVec4(style.Colors[ImGuiCol_ButtonActive], UiPalette::WidgetActive),
                  "active colors #4A6472");
            Check(NearVec4(style.Colors[ImGuiCol_Text], UiPalette::TextPrimary) &&
                      NearVec4(style.Colors[ImGuiCol_TextDisabled], UiPalette::TextMuted) &&
                      style.DisabledAlpha == 1.0F,
                  "text/muted colors exact and DisabledAlpha 1");
            Check(NearVec4(style.Colors[ImGuiCol_NavCursor], UiPalette::Focus), "NavCursor uses Focus #E6EAF0");

            std::size_t allowedSlotCount = 0;
            std::size_t finiteSlotCount = 0;
            for (int i = 0; i < ImGuiCol_COUNT; ++i)
            {
                const ImVec4& c = style.Colors[i];
                if (std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z) && std::isfinite(c.w) &&
                    c.x >= 0.0F && c.x <= 1.0F && c.y >= 0.0F && c.y <= 1.0F &&
                    c.z >= 0.0F && c.z <= 1.0F && c.w >= 0.0F && c.w <= 1.0F)
                {
                    ++finiteSlotCount;
                }
                bool allowed = false;
                for (const ImVec4& paletteColor : allowedColors)
                {
                    if (NearVec4(c, paletteColor, 0.0F))
                    {
                        allowed = true;
                        break;
                    }
                }
                if (allowed)
                {
                    ++allowedSlotCount;
                }
            }
            Check(finiteSlotCount == static_cast<std::size_t>(ImGuiCol_COUNT), "every ImGuiCol slot finite in [0,1]");
            Check(allowedSlotCount == static_cast<std::size_t>(ImGuiCol_COUNT),
                  "every ImGuiCol slot mapped to an approved palette token (no ImGui default blues)");
        }
    }

    Check(!IsSupportedUiScalePercent(0U) && !IsSupportedUiScalePercent(110U) && !IsSupportedUiScalePercent(300U),
          "unsupported UI scales rejected by IsSupportedUiScalePercent");

    ImGuiStyle reused;
    const auto initialApply = ApplyGeneratorStyle(reused, 200U, 2.0F);
    Check(initialApply.HasValue(), "ApplyGeneratorStyle(ImGuiStyle&) 200%/2x succeeds");
    const auto secondApply = ApplyGeneratorStyle(reused, 125U, 1.25F);
    const auto fresh125 = BuildGeneratorStyle(125U, 1.25F);
    Check(secondApply.HasValue() && fresh125.HasValue(), "re-application and fresh build succeed");
    if (secondApply.HasValue() && fresh125.HasValue())
    {
        Check(SameGeometryAndPalette(reused, fresh125.Value()), "repeated scale changes produce fresh non-accumulating style");
    }

    for (const std::uint32_t badScale : {0U, 99U, 110U, 250U, 300U})
    {
        const auto badBuilt = BuildGeneratorStyle(badScale, 1.0F);
        Check(!badBuilt.HasValue() && badBuilt.Error().Code == ErrorCode::InvalidInput &&
                  badBuilt.Error().Field.has_value() && *badBuilt.Error().Field == "uiScale",
              "unsupported UI scale returns InvalidInput with uiScale field");
        const ImGuiStyle before = reused;
        const auto badApply = ApplyGeneratorStyle(reused, badScale, 1.0F);
        Check(!badApply.HasValue() && SameGeometryAndPalette(reused, before),
              "failed style apply leaves target ImGuiStyle unchanged");
    }

    const float nanValue = std::numeric_limits<float>::quiet_NaN();
    const float infValue = std::numeric_limits<float>::infinity();
    for (const float badDpi : {0.0F, -1.0F, nanValue, infValue})
    {
        const auto badBuilt = BuildGeneratorStyle(100U, badDpi);
        Check(!badBuilt.HasValue() && badBuilt.Error().Code == ErrorCode::InvalidInput &&
                  badBuilt.Error().Field.has_value() && *badBuilt.Error().Field == "dpiScale",
              "non-positive or non-finite dpiScale rejected with dpiScale field");
    }
}

void TestLiveImGuiContextFontsAndFrames()
{
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGuiContext* context = ImGui::CreateContext();
    Check(context != nullptr, "ImGui::CreateContext succeeds");
    if (context == nullptr)
    {
        return;
    }
    ImGui::SetCurrentContext(context);

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(1600.0F, 900.0F);
    io.DeltaTime = 1.0F / 60.0F;

    const auto loaded = LoadGeneratorFonts(*context);
    Check(loaded.HasValue(), "LoadGeneratorFonts loads Segoe UI regular and semibold from OS fonts");
    if (loaded.HasValue())
    {
        const GeneratorFonts fonts = loaded.Value();
        Check(fonts.Regular != nullptr && fonts.Semibold != nullptr && fonts.Regular != fonts.Semibold,
              "regular and semibold font pointers non-null and distinct");
        Check(io.FontDefault == fonts.Regular, "io.FontDefault set to Segoe UI regular");
        Check(fonts.Regular != nullptr && fonts.Regular->Sources.Size >= 1 &&
                  NearFloat(fonts.Regular->Sources[0]->SizePixels, 16.0F),
              "Segoe UI regular source SizePixels is 16px");
        Check(fonts.Semibold != nullptr && fonts.Semibold->Sources.Size >= 1 &&
                  NearFloat(fonts.Semibold->Sources[0]->SizePixels, 16.0F),
              "Segoe UI semibold source SizePixels is 16px");
        Check(std::strstr(fonts.Regular->GetDebugName(), "SegoeUI") != nullptr &&
                  std::strstr(fonts.Semibold->GetDebugName(), "Semibold") != nullptr,
              "font debug names identify regular and semibold sources");

        const int atlasFontCountBefore = io.Fonts->Fonts.Size;
        const auto loadedAgain = LoadGeneratorFonts(*context);
        Check(loadedAgain.HasValue() && loadedAgain.Value() == fonts &&
                  io.Fonts->Fonts.Size == atlasFontCountBefore,
              "LoadGeneratorFonts is idempotent per context without adding duplicate fonts");
    }

    unsigned char* atlasPixels = nullptr;
    int atlasWidth = 0;
    int atlasHeight = 0;
    io.Fonts->GetTexDataAsRGBA32(&atlasPixels, &atlasWidth, &atlasHeight);
    Check(atlasPixels != nullptr && atlasWidth > 0 && atlasHeight > 0,
          "CPU font atlas pixels built for backend-less ImGui context");

    for (const std::uint32_t scalePercent : SupportedUiScalePercent)
    {
        for (const float dpiScale : {1.0F, 1.5F})
        {
            const auto applied = ApplyGeneratorStyle(*context, scalePercent, dpiScale);
            Check(applied.HasValue(), "ApplyGeneratorStyle(context) succeeds");
            ImGui::SetCurrentContext(context);
            const ImGuiIO& currentIo = ImGui::GetIO();
            Check((currentIo.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) != 0,
                  "keyboard navigation flag enabled for visible focus");
            Check(currentIo.ConfigNavCursorVisibleAuto && !currentIo.ConfigNavCursorVisibleAlways,
                  "navigation focus cursor visible for keyboard and hidden after mouse input");

            ImGui::NewFrame();
            const float expectedFontSize = std::round(UiFontSizePx * (static_cast<float>(scalePercent) / 100.0F) * dpiScale);
            Check(NearFloat(ImGui::GetFontSize(), expectedFontSize, 1e-4F),
                  "ImGui::GetFontSize matches scaled Segoe UI font size in live NewFrame");
            Check(NearFloat(ImGui::GetFrameHeight(), 28.0F * (static_cast<float>(scalePercent) / 100.0F) * dpiScale, 1e-4F),
                  "ImGui::GetFrameHeight matches 28px scaled control height in live NewFrame");
            ImGui::Render();
        }
    }

    ImGui::SetCurrentContext(context);
    ImGui::SetCurrentContext(previous);
    ImGui::DestroyContext(context);
    Check(ImGui::GetCurrentContext() == previous, "previous current ImGui context restored after destroy");
}
}

int main()
{
    TestStringInventory();
    TestConstantsAndPaletteTokens();
    TestStyleScalesAndPaletteMapping();
    TestLiveImGuiContextFontsAndFrames();

    std::cout << "UiContractTests: checks=" << Checks << " failures=" << Failures
              << " strings=" << UiStringCount
              << " scales=100,125,150,200\n";
    return Failures == 0 ? 0 : 1;
}
