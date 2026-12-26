#include "ImGuiGeneratorView.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "AppConfig.h"
#include "UiStrings.h"

#include "TheStars/Core/SettingDescriptor.h"
#include "TheStars/D3D11/RenderStatistics.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <string_view>
#include <utility>

namespace
{
using namespace TheStars;

const char* TextOf(const char* stringId) noexcept
{
    const UiString* entry = FindUiString(stringId);
    return (entry != nullptr && entry->Text != nullptr) ? entry->Text : "";
}

void PushScopedId(const char* id) noexcept
{
    ImGui::PushID(id != nullptr ? id : "");
}

void DrawItemFocusOutline()
{
    if (ImGui::IsItemFocused() && !ImGui::IsItemDisabled())
    {
        ImGui::GetWindowDrawList()->AddRect(
            ImGui::GetItemRectMin(),
            ImGui::GetItemRectMax(),
            ImGui::GetColorU32(UiPalette::Focus),
            ImGui::GetStyle().FrameRounding,
            ImDrawFlags_None,
            FocusOutlineThicknessPx);
    }
}

void DrawTooltip(const char* tipId)
{
    if (tipId != nullptr && tipId[0] != '\0')
    {
        ImGui::SetItemTooltip("%s", TextOf(tipId));
    }
}

class WindowPaddingGuard final
{
public:
    explicit WindowPaddingGuard(const ImVec2& value) noexcept
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, value);
    }

    ~WindowPaddingGuard() noexcept
    {
        ImGui::PopStyleVar();
    }

    WindowPaddingGuard(const WindowPaddingGuard&) = delete;
    WindowPaddingGuard& operator=(const WindowPaddingGuard&) = delete;
};

class DisabledGuard final
{
public:
    explicit DisabledGuard(bool disabled) noexcept
    {
        ImGui::BeginDisabled(disabled);
    }

    ~DisabledGuard() noexcept
    {
        ImGui::EndDisabled();
    }

    DisabledGuard(const DisabledGuard&) = delete;
    DisabledGuard& operator=(const DisabledGuard&) = delete;
};

void ReplaceToken(std::string& text, const char* token, const std::string_view value)
{
    const std::string_view key(token);
    if (key.empty())
    {
        return;
    }
    std::size_t pos = 0;
    while ((pos = text.find(key.data(), pos, key.size())) != std::string::npos)
    {
        text.replace(pos, key.size(), value.data(), value.size());
        pos += value.size();
    }
}

void PathToUtf8Into(const std::filesystem::path& path, std::string& out);
void WideViewToUtf8Into(std::wstring_view wide, std::string& out);

const char* FaceSuffix(CubemapFace face) noexcept
{
    switch (face)
    {
    case CubemapFace::PositiveX: return "PX";
    case CubemapFace::NegativeX: return "NX";
    case CubemapFace::PositiveY: return "PY";
    case CubemapFace::NegativeY: return "NY";
    case CubemapFace::PositiveZ: return "PZ";
    case CubemapFace::NegativeZ: return "NZ";
    default: return "PX";
    }
}

void FormatStatusText(const GeneratorViewState& state, std::string& out)
{
    if (!state.StatusStringId.empty())
    {
        for (std::size_t i = state.Notifications.size(); i > 0; --i)
        {
            const GeneratorNotification& notification = state.Notifications[i - 1U];
            if (!notification.StringId.empty() && notification.StringId == state.StatusStringId &&
                !notification.Text.empty())
            {
                out = notification.Text;
                return;
            }
        }
    }

    out = TextOf(state.StatusStringId.c_str());

    char numberBuffer[64]{};
    ReplaceToken(out, "{name}", state.ActiveDisplayName);
    std::snprintf(numberBuffer, sizeof(numberBuffer), "%llu", static_cast<unsigned long long>(state.ActiveStarCount));
    ReplaceToken(out, "{count}", numberBuffer);
    std::snprintf(numberBuffer, sizeof(numberBuffer), "%lld", static_cast<long long>(std::llround(state.LastGenerationElapsedMs)));
    ReplaceToken(out, "{milliseconds}", numberBuffer);
    std::snprintf(numberBuffer, sizeof(numberBuffer), "%u", state.ExportProgressCurrent);
    ReplaceToken(out, "{current}", numberBuffer);
    ReplaceToken(out, "{face}", FaceSuffix(state.ExportProgressFace));

    if (out.find("{path}") != std::string::npos)
    {
        std::string localPath;
        PathToUtf8Into(state.ActiveCatalogPath, localPath);
        ReplaceToken(out, "{path}", localPath);
    }
    if (out.find("{error}") != std::string::npos)
    {
        ReplaceToken(out, "{error}", state.LastError.has_value() ? state.LastError->Message : std::string{});
    }
    if (out.find("{details}") != std::string::npos)
    {
        ReplaceToken(out, "{details}", state.LastError.has_value() ? state.LastError->Message : std::string{});
    }
}

void WideViewToUtf8Into(std::wstring_view wide, std::string& out)
{
    if (wide.empty() || wide.size() > 0x7FFFFFFFU)
    {
        out.clear();
        return;
    }
    const int inputLength = static_cast<int>(wide.size());
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), inputLength, nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
    {
        out.clear();
        return;
    }
    out.resize(static_cast<std::size_t>(needed));
    const int written = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), inputLength, out.data(), needed, nullptr, nullptr);
    if (written != needed)
    {
        out.clear();
        return;
    }
    out.resize(static_cast<std::size_t>(written));
}

void PathToUtf8Into(const std::filesystem::path& path, std::string& out)
{
    const std::wstring& wide = path.native();
    WideViewToUtf8Into(std::wstring_view(wide.data(), wide.size()), out);
}

bool SliderFloatDesc(
    const char* settingId,
    const char* labelId,
    const char* tipId,
    float& value,
    float fallbackMin,
    float fallbackMax)
{
    float minValue = fallbackMin;
    float maxValue = fallbackMax;
    if (const SettingDescriptor* descriptor = FindSettingDescriptor(settingId); descriptor != nullptr)
    {
        minValue = static_cast<float>(descriptor->UiMinimum);
        maxValue = static_cast<float>(descriptor->UiMaximum);
    }
    PushScopedId(settingId);
    const bool changed = ImGui::SliderFloat(
        TextOf(labelId != nullptr ? labelId : settingId),
        &value,
        minValue,
        maxValue,
        "%.2f",
        ImGuiSliderFlags_AlwaysClamp);
    DrawItemFocusOutline();
    DrawTooltip(tipId);
    ImGui::PopID();
    return changed;
}

bool SliderIntDesc(
    const char* settingId,
    const char* labelId,
    const char* tipId,
    int& value,
    int fallbackMin,
    int fallbackMax)
{
    int minValue = fallbackMin;
    int maxValue = fallbackMax;
    if (const SettingDescriptor* descriptor = FindSettingDescriptor(settingId); descriptor != nullptr)
    {
        minValue = static_cast<int>(descriptor->UiMinimum);
        maxValue = static_cast<int>(descriptor->UiMaximum);
    }
    PushScopedId(settingId);
    const bool changed = ImGui::SliderInt(
        TextOf(labelId != nullptr ? labelId : settingId),
        &value,
        minValue,
        maxValue,
        "%d",
        ImGuiSliderFlags_AlwaysClamp);
    DrawItemFocusOutline();
    DrawTooltip(tipId);
    ImGui::PopID();
    return changed;
}

struct FloatSettingField
{
    const char* SettingId;
    float GenerationSettings::* Field;
    const char* LabelId;
    const char* TipId;
    float MinFallback;
    float MaxFallback;
};

constexpr FloatSettingField kMainGenFloats[] = {
    {"generation.minMagnitude", &GenerationSettings::MinMagnitude, "generation.minMagnitude", "generation.magnitudeTip", -2.0F, 3.0F},
    {"generation.maxMagnitude", &GenerationSettings::MaxMagnitude, "generation.maxMagnitude", "generation.magnitudeTip", 5.0F, 12.0F},
    {"generation.mainSequenceStrength", &GenerationSettings::MainSequenceStrength, "generation.mainSequence", "generation.mainSequenceTip", 0.0F, 1.0F},
    {"generation.redGiantFrequency", &GenerationSettings::RedGiantFrequency, "generation.redGiant", "generation.redGiantTip", 0.0F, 1.0F},
    {"generation.colorSaturation", &GenerationSettings::ColorSaturation, "generation.colorSaturation", "generation.colorSaturationTip", 0.5F, 4.0F},
};

constexpr FloatSettingField kAdvancedGenFloats[] = {
    {"generation.magnitudeBias", &GenerationSettings::MagnitudeBias, "generation.magnitudeBias", "generation.magnitudeBiasTip", 0.02F, 0.5F},
    {"generation.populationBias", &GenerationSettings::PopulationBias, "generation.populationBias", "generation.populationBiasTip", -1.0F, 1.0F},
    {"generation.clustering", &GenerationSettings::Clustering, "generation.clustering", "generation.clusteringTip", 0.0F, 1.0F},
};

constexpr FloatSettingField kGalacticFloats[] = {
    {"generation.discFlatness", &GenerationSettings::DiscFlatness, "generation.discFlatness", "generation.galacticTip", 0.0F, 1.0F},
    {"generation.discFalloff", &GenerationSettings::DiscFalloff, "generation.discFalloff", "generation.galacticTip", 0.5F, 10.0F},
    {"generation.bandBoost", &GenerationSettings::BandBoost, "generation.bandBoost", "generation.galacticTip", 0.0F, 10.0F},
    {"generation.bandSharpness", &GenerationSettings::BandSharpness, "generation.bandSharpness", "generation.galacticTip", 1.0F, 50.0F},
    {"generation.bulgeIntensity", &GenerationSettings::BulgeIntensity, "generation.bulgeIntensity", "generation.galacticTip", 0.0F, 20.0F},
    {"generation.bulgeWidth", &GenerationSettings::BulgeWidth, "generation.bulgeWidth", "generation.galacticTip", 0.01F, 1.57F},
    {"generation.bulgeHeight", &GenerationSettings::BulgeHeight, "generation.bulgeHeight", "generation.galacticTip", 0.01F, 1.0F},
    {"generation.bulgeSoftness", &GenerationSettings::BulgeSoftness, "generation.bulgeSoftness", "generation.galacticTip", 0.0F, 1.0F},
    {"generation.bulgeNoiseScale", &GenerationSettings::BulgeNoiseScale, "generation.bulgeNoiseScale", "generation.galacticTip", 0.0F, 100.0F},
    {"generation.bulgeNoiseStrength", &GenerationSettings::BulgeNoiseStrength, "generation.bulgeNoiseStrength", "generation.galacticTip", 0.0F, 1.0F},
};

template <std::size_t N>
bool DrawFloatFieldTable(GenerationSettings& draft, const FloatSettingField (&table)[N])
{
    bool changed = false;
    for (const auto& entry : table)
    {
        if (SliderFloatDesc(entry.SettingId, entry.LabelId, entry.TipId, draft.*(entry.Field), entry.MinFallback, entry.MaxFallback))
        {
            changed = true;
        }
    }
    return changed;
}
}

namespace TheStars
{
GeneratorLayout ComputeGeneratorLayout(
    float clientWidth,
    float clientHeight,
    float menuBarHeight,
    float statusBarHeight,
    float panelWidthPx,
    bool uiVisible)
{
    const float width = std::max(0.0F, clientWidth);
    const float height = std::max(0.0F, clientHeight);
    const float menuH = std::clamp(menuBarHeight, 0.0F, height);
    const float statusH = uiVisible ? std::clamp(statusBarHeight, 0.0F, height - menuH) : 0.0F;
    const float panelW = std::min(
        std::clamp(panelWidthPx, SettingsPanelMinWidthPx, SettingsPanelMaxWidthPx),
        std::max(0.0F, width));

    const float statusTop = height - statusH;
    GeneratorLayout layout{};
    layout.Menu = GeneratorRect{0.0F, 0.0F, width, menuH};
    layout.Status = uiVisible
        ? GeneratorRect{0.0F, statusTop, width, height}
        : GeneratorRect{0.0F, height, width, height};
    layout.Panel = uiVisible
        ? GeneratorRect{std::max(0.0F, width - panelW), menuH, width, statusTop}
        : GeneratorRect{width, menuH, width, statusTop};
    layout.Viewport = GeneratorRect{
        0.0F,
        menuH,
        uiVisible ? layout.Panel.Left : width,
        statusTop};
    if (layout.Viewport.Bottom < layout.Viewport.Top)
    {
        layout.Viewport.Bottom = layout.Viewport.Top;
    }
    if (layout.Viewport.Right < layout.Viewport.Left)
    {
        layout.Viewport.Right = layout.Viewport.Left;
    }
    return layout;
}

void GeneratorViewActions::Clear() noexcept
{
    Flags = 0;
    RenderSettings.reset();
    GenerationSettings.reset();
    Rotation.reset();
    ApplicationSettings.reset();
    ExportOptions.reset();
    LoadCatalogPath.reset();
}

ImGuiGeneratorView::ImGuiGeneratorView(
    GeneratorFonts fonts,
    const std::filesystem::path& bundledCatalogPath)
    : Fonts_(fonts), BundledCatalogPath_(bundledCatalogPath)
{
}

GeneratorViewTab ImGuiGeneratorView::ActiveTab() const noexcept
{
    return ActiveTab_;
}

void ImGuiGeneratorView::SelectTab(GeneratorViewTab tab) noexcept
{
    ActiveTab_ = tab;
    TabSelectPending_ = true;
}

float ImGuiGeneratorView::PanelWidth() const noexcept
{
    return PanelWidthPx_;
}

void ImGuiGeneratorView::SetPanelWidth(float widthPx) noexcept
{
    PanelWidthPx_ = std::clamp(widthPx, SettingsPanelMinWidthPx, SettingsPanelMaxWidthPx);
}

void ImGuiGeneratorView::RequestSaveOverwritePrompt()
{
    ShowOverwriteConfirm_ = true;
}

void ImGuiGeneratorView::SetExternalError(const Error& error)
{
    ViewError_ = error;
}

GeneratorRect ImGuiGeneratorView::LastViewportRect() const noexcept
{
    return LastViewportRect_;
}

void ImGuiGeneratorView::DrawSectionHeading(const char* stringId, float fontSizeBaseUnscaled) const
{
    ImGui::PushFont(Fonts_.Semibold, fontSizeBaseUnscaled);
    ImGui::PushStyleColor(ImGuiCol_Text, UiPalette::Accent);
    ImGui::SeparatorText(TextOf(stringId));
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void ImGuiGeneratorView::DrawMenuBar(const GeneratorViewState& state, GeneratorViewActions& actions)
{
    if (!ImGui::BeginMainMenuBar())
    {
        return;
    }
    MenuBarHeightActual_ = ImGui::GetWindowSize().y;

    if (ImGui::BeginMenu(TextOf("menu.file")))
    {
        if (ImGui::MenuItem(TextOf("file.loadCatalog"), "Ctrl+O"))
        {
            actions.Flags |= kViewActionLoadCatalogDialog;
        }
        {
            DisabledGuard saveGate(state.ReadOnly || state.ActiveCatalog == nullptr);
            if (ImGui::MenuItem(TextOf("file.saveCatalog"), "Ctrl+S"))
            {
                actions.Flags |= kViewActionSaveCatalog;
            }
        }
        {
            DisabledGuard saveAsGate(state.ActiveCatalog == nullptr);
            if (ImGui::MenuItem(TextOf("file.saveCatalogAs"), nullptr))
            {
                actions.Flags |= kViewActionSaveCatalogAs;
            }
        }
        {
            DisabledGuard recipeGate(state.ReadOnly);
            if (ImGui::MenuItem(TextOf("file.loadRecipe"), nullptr))
            {
                actions.Flags |= kViewActionLoadRecipeDialog;
            }
        }
        if (ImGui::MenuItem(TextOf("file.saveRecipe"), nullptr))
        {
            actions.Flags |= kViewActionSaveRecipeDialog;
        }
        ImGui::Separator();
        if (ImGui::MenuItem(TextOf("file.exit"), nullptr))
        {
            actions.Flags |= kViewActionExitRequested;
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(TextOf("menu.view")))
    {
        if (ImGui::MenuItem(TextOf("view.showUi"), "F1", state.UiVisible))
        {
            actions.Flags |= kViewActionToggleUiVisible;
        }
        if (ImGui::MenuItem(TextOf("view.resetView"), "Home"))
        {
            actions.Flags |= kViewActionResetCameraView;
        }
        ImGui::Separator();
        {
            bool vsync = state.Settings.Vsync;
            if (ImGui::MenuItem(TextOf("settings.vsync"), nullptr, vsync))
            {
                ApplicationSettings updated = state.Settings;
                updated.Vsync = !vsync;
                actions.ApplicationSettings = updated;
            }
        }
        if (ImGui::BeginMenu(TextOf("settings.uiScale")))
        {
            for (const std::uint32_t scalePercent : SupportedUiScalePercent)
            {
                char scaleLabel[16]{};
                std::snprintf(scaleLabel, sizeof(scaleLabel), "%u%%", scalePercent);
                const bool selected = state.Settings.UiScale == static_cast<int>(scalePercent);
                if (ImGui::MenuItem(scaleLabel, nullptr, selected))
                {
                    ApplicationSettings updated = state.Settings;
                    updated.UiScale = static_cast<int>(scalePercent);
                    actions.ApplicationSettings = updated;
                }
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(TextOf("menu.export")))
    {
        if (ImGui::MenuItem(TextOf("export.open"), nullptr))
        {
            SelectTab(GeneratorViewTab::Export);
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(TextOf("menu.help")))
    {
        if (ImGui::MenuItem(TextOf("help.documentation"), nullptr))
        {
            ShowAbout_ = true;
        }
        if (ImGui::MenuItem(TextOf("help.about"), nullptr))
        {
            ShowAbout_ = true;
        }
        ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
}

void ImGuiGeneratorView::DrawStatusBar(
    const GeneratorViewState& state,
    const GeneratorRect& rect,
    float statusHeight)
{
    FormatStatusText(state, StatusScratch_);

    ImGui::SetNextWindowPos(ImVec2(rect.Left, rect.Top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(rect.Right - rect.Left, statusHeight), ImGuiCond_Always);
    const float uiScaleFactor = ImGui::GetStyle().FontScaleMain;
    const float dpiScale = ImGui::GetStyle().FontScaleDpi;
    const float effectiveScale = uiScaleFactor * dpiScale;
    const WindowPaddingGuard padding(ImVec2(
        UiBaseSpacingPx * effectiveScale,
        (StatusBarHeightPx - UiFontSizePx) * 0.5F * effectiveScale));
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##statusBar", nullptr, flags))
    {
        ImGui::TextUnformatted(StatusScratch_.c_str());
    }
    ImGui::End();
}

void ImGuiGeneratorView::DrawToast(const GeneratorViewState& state, const GeneratorLayout& layout)
{
    const GeneratorNotification* latest = nullptr;
    for (std::size_t i = state.Notifications.size(); i > 0; --i)
    {
        if (state.Notifications[i - 1U].Severity != NotificationSeverity::Error &&
            !state.Notifications[i - 1U].Text.empty())
        {
            latest = &state.Notifications[i - 1U];
            break;
        }
    }
    if (latest == nullptr)
    {
        return;
    }

    ScratchC_.assign(latest->StringId);
    ScratchC_.append("\n");
    ScratchC_.append(latest->Text);
    const double now = ImGui::GetTime();
    if (ScratchC_ != ActiveToastKey_ || ToastStartTime_ < 0.0)
    {
        ActiveToastKey_ = ScratchC_;
        ToastStartTime_ = now;
    }
    const double durationSeconds = static_cast<double>(SuccessToastDurationMs) / 1000.0;
    if (now - ToastStartTime_ >= durationSeconds)
    {
        return;
    }

    const float effectiveScale = ImGui::GetStyle().FontScaleMain * ImGui::GetStyle().FontScaleDpi;
    const float toastHeight = ImGui::GetFontSize() + 2.0F * UiBaseSpacingPx * effectiveScale;
    const float posX = layout.Viewport.Left + UiBaseSpacingPx * effectiveScale;
    const float posY = layout.Viewport.Bottom - toastHeight - UiBaseSpacingPx * effectiveScale;

    ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0.0F, 0.0F), ImVec2(layout.Viewport.Right - posX, layout.Viewport.Bottom - posY));
    const ImVec4 bgColor = UiPalette::Panel;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, bgColor);
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##toastOverlay", nullptr, flags))
    {
        const ImVec4 textColor = latest->Severity == NotificationSeverity::Success
            ? UiPalette::Success
            : (latest->Severity == NotificationSeverity::Warning ? UiPalette::Warning : UiPalette::TextPrimary);
        ImGui::PushTextWrapPos(ImGui::GetWindowPos().x + std::max(120.0F, layout.Viewport.Right - posX - 16.0F));
        ImGui::TextColored(textColor, "%s", latest->Text.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

void ImGuiGeneratorView::DrawModals(
    const GeneratorViewState& state,
    const GeneratorLayout& layout,
    GeneratorViewActions& actions)
{
    const float centerX = layout.Menu.Right * 0.5F;
    const float centerY = ImGui::GetMainViewport()->Size.y * 0.5F;

    if (ShowUnlockConfirm_)
    {
        ImGui::SetNextWindowPos(ImVec2(centerX, centerY), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##unlockConfirm", nullptr, flags))
        {
            ScratchA_ = TextOf("confirm.unlock");
            ReplaceToken(ScratchA_, "{name}", state.ActiveDisplayName);
            ImGui::TextWrapped("%s", ScratchA_.c_str());
            if (ImGui::Button(TextOf("catalog.unlock")))
            {
                DrawItemFocusOutline();
                actions.Flags |= kViewActionUnlockConfirmed;
                ShowUnlockConfirm_ = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(TextOf("common.cancel")))
            {
                ShowUnlockConfirm_ = false;
            }
        }
        ImGui::End();
    }

    if (ShowDeleteConfirm_)
    {
        ImGui::SetNextWindowPos(ImVec2(centerX, centerY), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##deleteConfirm", nullptr, flags))
        {
            ScratchA_ = TextOf("confirm.delete");
            ReplaceToken(ScratchA_, "{name}", state.ActiveDisplayName);
            ImGui::TextWrapped("%s", ScratchA_.c_str());
            if (ImGui::Button(TextOf("catalog.delete")))
            {
                actions.Flags |= kViewActionDeleteConfirmed;
                ShowDeleteConfirm_ = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(TextOf("common.cancel")))
            {
                ShowDeleteConfirm_ = false;
            }
        }
        ImGui::End();
    }

    if (ShowOverwriteConfirm_)
    {
        ImGui::SetNextWindowPos(ImVec2(centerX, centerY), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##overwriteConfirm", nullptr, flags))
        {
            ImGui::TextUnformatted(TextOf("confirm.overwrite"));
            if (ImGui::Button(TextOf("common.overwrite")))
            {
                actions.Flags |= kViewActionOverwriteConfirmed;
                ShowOverwriteConfirm_ = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(TextOf("common.cancel")))
            {
                actions.Flags |= kViewActionOverwriteCancelled;
                ShowOverwriteConfirm_ = false;
            }
        }
        ImGui::End();
    }

    if (ShowAbout_)
    {
        ImGui::SetNextWindowPos(ImVec2(centerX, centerY), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin(TextOf("about.title"), &ShowAbout_, flags))
        {
            ScratchA_ = TextOf("about.version");
            ReplaceToken(ScratchA_, "{version}", TheStars::Version);
            ImGui::TextUnformatted(ScratchA_.c_str());
            ImGui::TextUnformatted(TextOf("about.projectLink"));
            ImGui::TextColored(UiPalette::Accent, "%s", "https://github.com/DGerry83/TheStars");
            if (ImGui::Button(TextOf("about.licenses")))
            {
                ShowLicenses_ = !ShowLicenses_;
            }
            if (ShowLicenses_)
            {
                ImGui::Separator();
                ImGui::BulletText("%s", "TheStars code: MIT License");
                ImGui::BulletText("%s", "Cinematic Shaders adaptations: MIT License (DGerry83)");
                ImGui::BulletText("%s", "HYG Database / Astronexus / ESA Hipparcos: CC BY-SA 4.0 (Astronexus)");
                ImGui::BulletText("%s", "Tycho-2 Catalogue: CC BY-NC 3.0 IGO (noncommercial)");
                ImGui::BulletText("%s", "Dear ImGui v1.93.1: MIT License (Omar Cornut)");
                ImGui::BulletText("%s", "nlohmann/json v3.12.0: MIT License (Niels Lohmann)");
                ImGui::BulletText("%s", "Godot Starlight inspiration: Tiffany352");
            }
            if (ImGui::Button(TextOf("common.cancel")))
            {
                ShowAbout_ = false;
            }
        }
        ImGui::End();
    }

    const Error* activeError = state.LastError.has_value()
        ? &*state.LastError
        : (ViewError_.has_value() ? &*ViewError_ : nullptr);
    if (activeError != nullptr && !ShowOverwriteConfirm_)
    {
        ImGui::SetNextWindowPos(ImVec2(centerX, centerY), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        bool dismissClicked = false;
        if (ImGui::Begin("##errorDialog", nullptr, flags))
        {
            ImGui::PushStyleColor(ImGuiCol_Text, UiPalette::Error);
            ImGui::TextWrapped("%s", activeError->Message.c_str());
            ImGui::PopStyleColor();
            if (activeError->Field.has_value())
            {
                ImGui::TextColored(UiPalette::TextMuted, "%s", activeError->Field->c_str());
            }
            dismissClicked = ImGui::Button(TextOf("common.cancel"));
        }
        ImGui::End();
        if (dismissClicked)
        {
            ViewError_.reset();
            actions.Flags |= kViewActionDismissError;
        }
    }
}

namespace
{
void DrawFocusRect(const ImVec2& minR, const ImVec2& maxR)
{
    ImGui::GetWindowDrawList()->AddRect(
        minR,
        maxR,
        ImGui::GetColorU32(UiPalette::Focus),
        ImGui::GetStyle().FrameRounding,
        ImDrawFlags_None,
        FocusOutlineThicknessPx);
}

bool EnumComboInt(
    const char* idScope,
    const char* labelId,
    const char* tipId,
    int& value,
    const std::span<const std::pair<const char*, int>> options)
{
    PushScopedId(idScope);
    const char* previewLabel = options.empty() ? "" : TextOf(options[0].first);
    for (const auto& option : options)
    {
        if (option.second == value)
        {
            previewLabel = TextOf(option.first);
            break;
        }
    }
    bool changed = false;
    const bool open = ImGui::BeginCombo(TextOf(labelId), previewLabel);
    bool itemFocused = false;
    ImVec2 rectMin{};
    ImVec2 rectMax{};
    if (open)
    {
        itemFocused = ImGui::IsItemFocused();
        rectMin = ImGui::GetItemRectMin();
        rectMax = ImGui::GetItemRectMax();
        for (const auto& option : options)
        {
            if (ImGui::Selectable(TextOf(option.first), option.second == value))
            {
                value = option.second;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    if (itemFocused && !ImGui::IsItemDisabled())
    {
        DrawFocusRect(rectMin, rectMax);
    }
    DrawTooltip(tipId);
    ImGui::PopID();
    return changed;
}

void LabelValueRow(const char* labelId, const char* value, float labelColumnWidth)
{
    ImGui::TextColored(UiPalette::TextMuted, "%s", TextOf(labelId));
    ImGui::SameLine(labelColumnWidth);
    ImGui::TextUnformatted(value != nullptr ? value : "");
}
}

void ImGuiGeneratorView::DrawStarfieldTab(const GeneratorViewState& state, GeneratorViewActions& actions)
{
    const float effectiveScale = ImGui::GetStyle().FontScaleMain * ImGui::GetStyle().FontScaleDpi;
    const float labelW = std::max(110.0F * effectiveScale, ImGui::GetContentRegionAvail().x * 0.40F);

    DrawSectionHeading("section.catalog", 0.0F);
    {
        const char* activeName = state.ActiveCatalog != nullptr
            ? state.ActiveDisplayName.c_str()
            : TextOf("catalog.none");
        ImGui::TextUnformatted(TextOf("catalog.active"));
        ImGui::TextColored(UiPalette::TextPrimary, "%s", activeName);

        if (!state.ActiveCatalogPath.empty())
        {
            const std::wstring& nativePath = state.ActiveCatalogPath.native();
            const std::size_t slashPos = nativePath.find_last_of(L"/\\");
            const std::wstring_view nameView = slashPos == std::wstring::npos
                ? std::wstring_view(nativePath.data(), nativePath.size())
                : std::wstring_view(nativePath.data() + slashPos + 1U, nativePath.size() - slashPos - 1U);
            WideViewToUtf8Into(nameView, PathScratch_);
        }
        else
        {
            PathScratch_ = TextOf("catalog.defaultFileName");
            PathScratch_.append(".bin");
        }
        LabelValueRow("catalog.displayName", state.ActiveDisplayName.empty() ? TextOf("catalog.none") : state.ActiveDisplayName.c_str(), labelW);
        LabelValueRow("catalog.fileName", PathScratch_.c_str(), labelW);

        if (state.ActiveCatalog != nullptr && state.ActiveCatalog->IsEmpty())
        {
            ImGui::TextColored(UiPalette::TextMuted, "%s", TextOf("status.emptyCatalog"));
        }

        {
            DisabledGuard gate(state.ReadOnly || state.ActiveCatalog == nullptr);
            PushScopedId("catalogSaveButton");
            if (ImGui::Button(TextOf("catalog.save")))
            {
                actions.Flags |= kViewActionSaveCatalog;
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }
        ImGui::SameLine();
        {
            PushScopedId("catalogNewButton");
            if (ImGui::Button(TextOf("catalog.new")))
            {
                actions.Flags |= kViewActionNewProceduralSky;
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }
        ImGui::SameLine();
        {
            DisabledGuard gate(state.ActiveCatalog == nullptr);
            PushScopedId("catalogSaveAsButton");
            if (ImGui::Button(TextOf("catalog.saveAs")))
            {
                actions.Flags |= kViewActionSaveCatalogAs;
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }

        if (state.ActiveCatalog != nullptr && state.ActiveCatalog->Metadata().ReadOnly)
        {
            PushScopedId("catalogReadOnlyBox");
            bool readOnlyChecked = state.ReadOnly;
            if (ImGui::Checkbox(TextOf("catalog.readOnly"), &readOnlyChecked))
            {
                if (readOnlyChecked)
                {
                    actions.Flags |= kViewActionProtectCatalog;
                }
                else
                {
                    ShowUnlockConfirm_ = true;
                }
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }
        if (state.ReadOnly)
        {
            PushScopedId("catalogUnlockButton");
            if (ImGui::Button(TextOf("catalog.unlock")))
            {
                ShowUnlockConfirm_ = true;
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }

        {
            DisabledGuard gate(state.ActiveCatalog == nullptr || state.ReadOnly ||
                               state.ActiveCatalogPath.empty() || state.ActiveCatalogPath == BundledCatalogPath_);
            PushScopedId("catalogDeleteButton");
            if (ImGui::Button(TextOf("catalog.delete")))
            {
                ShowDeleteConfirm_ = true;
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }

        PushScopedId("catalogOpenFolderButton");
        if (ImGui::Button(TextOf("catalog.openFolder")))
        {
            actions.Flags |= kViewActionOpenBrowseFolder;
        }
        DrawItemFocusOutline();
        ImGui::PopID();
        if (!state.CatalogBrowseFolder.empty())
        {
            PathToUtf8Into(state.CatalogBrowseFolder, PathScratch_);
            ImGui::TextColored(UiPalette::TextMuted, "%s", PathScratch_.c_str());
        }

        const ImGuiChildFlags childFlags = ImGuiChildFlags_Borders;
        const bool childOpen = ImGui::BeginChild(
            "##catalogListChild",
            ImVec2(0.0F, 150.0F * effectiveScale),
            childFlags);
        if (childOpen)
        {
            for (std::size_t i = 0; i < state.CatalogEntries.size(); ++i)
            {
                const CatalogMetadataEntry& entry = state.CatalogEntries[i];
                ImGui::PushID(static_cast<int>(i));
                PathScratch_ = entry.Metadata.ReadOnly ? TextOf("catalog.readOnlyPrefix") : "";
                PathScratch_.append(entry.Metadata.DisplayName);
                const bool isSelected = (SelectedCatalogIndex_ == static_cast<int>(i)) ||
                                        (!state.ActiveCatalogPath.empty() && entry.Path == state.ActiveCatalogPath);
                if (ImGui::Selectable(PathScratch_.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick))
                {
                    SelectedCatalogIndex_ = static_cast<int>(i);
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    {
                        actions.LoadCatalogPath = entry.Path;
                    }
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        const bool validSelection = SelectedCatalogIndex_ >= 0 &&
                                    static_cast<std::size_t>(SelectedCatalogIndex_) < state.CatalogEntries.size();
        {
            DisabledGuard loadGate(!validSelection);
            PushScopedId("catalogLoadSelectedButton");
            if (ImGui::Button(TextOf("catalog.load")) && validSelection)
            {
                actions.LoadCatalogPath = state.CatalogEntries[static_cast<std::size_t>(SelectedCatalogIndex_)].Path;
            }
            DrawItemFocusOutline();
            ImGui::PopID();
        }
    }

    DrawSectionHeading("section.rendering", 0.0F);
    RenderSettings renderDraft = state.Render;
    bool renderChanged = false;

    {
        static constexpr std::pair<const char*, int> kSizeModeOptions[] = {
            {"render.sizeAngular", 0},
            {"render.sizeLegacy", 1},
        };
        int modeIndex = renderDraft.SizeMode == StarSizeMode::Angular ? 0 : 1;
        if (EnumComboInt("renderSizeMode", "render.starSizeMode", nullptr, modeIndex, kSizeModeOptions))
        {
            renderDraft.SizeMode = modeIndex == 0 ? StarSizeMode::Angular : StarSizeMode::Legacy;
            renderChanged = true;
        }
    }
    if (renderDraft.SizeMode == StarSizeMode::Angular)
    {
        if (SliderFloatDesc("render.angularSigma", "render.starSoftness", "render.starSoftnessTip", renderDraft.AngularSigma, 1.0F, 2.0F))
        {
            renderChanged = true;
        }
    }
    else
    {
        if (SliderFloatDesc("render.legacyPixelSigma", "render.starSoftness", "render.starSoftnessTip", renderDraft.LegacyPixelSigma, 0.5F, 4.0F))
        {
            renderChanged = true;
        }
    }
    if (SliderFloatDesc("render.exposure", "render.exposure", "render.exposureTip", renderDraft.Exposure, -2.0F, 8.0F))
    {
        renderChanged = true;
    }
    {
        float thresholdUi = BloomThresholdToUi(renderDraft.BloomThreshold);
        if (SliderFloatDesc("render.bloomThreshold", "render.bloomThreshold", "render.bloomThresholdTip", thresholdUi, 0.0F, 10.0F))
        {
            renderDraft.BloomThreshold = BloomThresholdFromUi(thresholdUi);
            renderChanged = true;
        }
    }
    {
        float intensityUi = BloomIntensityToUi(std::max(0.0F, renderDraft.BloomIntensity));
        if (SliderFloatDesc("render.bloomIntensity", "render.bloomIntensity", "render.bloomIntensityTip", intensityUi, 0.0F, 2.0F))
        {
            renderDraft.BloomIntensity = std::clamp(BloomIntensityFromUi(intensityUi), 0.0F, 2.0F);
            renderChanged = true;
        }
    }
    {
        static constexpr std::pair<const char*, int> kBloomOptions[] = {
            {"render.bloomClassic", 0},
            {"render.bloomSoft", 1},
        };
        int bloomIndex = renderDraft.Bloom == BloomMode::Classic ? 0 : 1;
        if (EnumComboInt("renderBloomMode", "render.bloomMode", nullptr, bloomIndex, kBloomOptions))
        {
            renderDraft.Bloom = bloomIndex == 0 ? BloomMode::Classic : BloomMode::SoftHdr;
            renderChanged = true;
        }
    }
    {
        static constexpr std::pair<const char*, int> kToneMapOptions[] = {
            {"render.off", 0},
            {"render.aces", 1},
        };
        int toneIndex = renderDraft.Tonemapping == ToneMapping::Off ? 0 : 1;
        if (EnumComboInt("renderToneMapping", "render.toneMapping", nullptr, toneIndex, kToneMapOptions))
        {
            renderDraft.Tonemapping = toneIndex == 0 ? ToneMapping::Off : ToneMapping::ACES;
            renderChanged = true;
        }
    }
    {
        static constexpr std::pair<const char*, int> kOutputOptions[] = {
            {"render.linear", 0},
            {"render.srgb", 1},
        };
        int outIndex = renderDraft.Output == OutputTransform::Linear ? 0 : 1;
        if (EnumComboInt("renderOutputTransform", "render.outputTransform", nullptr, outIndex, kOutputOptions))
        {
            renderDraft.Output = outIndex == 0 ? OutputTransform::Linear : OutputTransform::Srgb;
            renderChanged = true;
        }
    }
    if (SliderFloatDesc("render.extinctionPreview", "render.extinction", "render.extinctionTip", renderDraft.ExtinctionPreview, 0.0F, 2.0F))
    {
        renderChanged = true;
    }
    if (SliderFloatDesc("render.dimmingPreview", "render.dimming", "render.dimmingTip", renderDraft.DimmingPreview, 0.0F, 2.0F))
    {
        renderChanged = true;
    }

    if (!state.RenderSettingsValid)
    {
        ScratchA_ = TextOf("error.invalidSettings");
        ReplaceToken(ScratchA_, "{details}", state.LastError.has_value() ? state.LastError->Message : std::string("render"));
        ImGui::TextColored(UiPalette::Error, "%s", ScratchA_.c_str());
    }

    DrawSectionHeading("section.catalogRotation", 0.0F);
    EulerDegrees rotationDraft = state.Rotation;
    bool rotationChanged = false;
    if (SliderFloatDesc("catalog.rotationX", "render.rotationX", "render.rotationTip", rotationDraft.X, 0.0F, 360.0F))
    {
        rotationChanged = true;
    }
    if (SliderFloatDesc("catalog.rotationY", "render.rotationY", "render.rotationTip", rotationDraft.Y, 0.0F, 360.0F))
    {
        rotationChanged = true;
    }
    if (SliderFloatDesc("catalog.rotationZ", "render.rotationZ", "render.rotationTip", rotationDraft.Z, 0.0F, 360.0F))
    {
        rotationChanged = true;
    }
    rotationDraft.X = std::clamp(rotationDraft.X, 0.0F, 360.0F);
    rotationDraft.Y = std::clamp(rotationDraft.Y, 0.0F, 360.0F);
    rotationDraft.Z = std::clamp(rotationDraft.Z, 0.0F, 360.0F);
    if (rotationChanged)
    {
        actions.Rotation = rotationDraft;
    }

    if (renderChanged)
    {
        actions.RenderSettings = renderDraft;
    }

    DrawSectionHeading("section.mainGeneration", 0.0F);
    GenerationSettings genDraft = state.Recipe.Settings;
    bool genChanged = false;
    {
        DisabledGuard genGate(state.ReadOnly);
        int seedValue = genDraft.Seed;
        if (SliderIntDesc("generation.seed", "generation.seed", "generation.seedTip", seedValue, 0, 99999))
        {
            genDraft.Seed = seedValue;
            genChanged = true;
        }
        ImGui::SameLine();
        PushScopedId("randomizeSeedButton");
        if (ImGui::Button(TextOf("generation.randomizeSeed")))
        {
            const std::uint32_t nextSeed =
                (static_cast<std::uint32_t>(std::max(0, genDraft.Seed)) * 1664525U + 1013904223U) % 100000U;
            genDraft.Seed = static_cast<int>(nextSeed);
            genChanged = true;
        }
        DrawItemFocusOutline();
        ImGui::PopID();

        int countValue = genDraft.Count;
        if (SliderIntDesc("generation.count", "generation.size", "generation.sizeTip", countValue, 1000, 100000))
        {
            genDraft.Count = countValue;
            genChanged = true;
        }
        int heroValue = genDraft.HeroCount;
        if (SliderIntDesc("generation.heroCount", "generation.heroCount", "generation.heroCountTip", heroValue, 16, 1024))
        {
            genDraft.HeroCount = heroValue;
            genChanged = true;
        }
        if (DrawFloatFieldTable(genDraft, kMainGenFloats))
        {
            genChanged = true;
        }
    }

    {
        const float fullButtonRowWidth = ImGui::GetContentRegionAvail().x;
        const float halfButtonWidth = std::max(40.0F, (fullButtonRowWidth - ImGui::GetStyle().ItemSpacing.x) * 0.5F);
        DisabledGuard generateGate(!state.CanGenerate);
        PushScopedId("generateCatalogButton");
        if (ImGui::Button(TextOf("generation.generate"), ImVec2(halfButtonWidth, 0.0F)))
        {
            actions.Flags |= kViewActionGenerate;
        }
        DrawItemFocusOutline();
        ImGui::PopID();
        ImGui::SameLine();
        DisabledGuard cancelGate(!state.CanCancel);
        PushScopedId("cancelGenerationButton");
        if (ImGui::Button(TextOf("generation.cancel"), ImVec2(halfButtonWidth, 0.0F)))
        {
            actions.Flags |= kViewActionCancelGeneration;
        }
        DrawItemFocusOutline();
        ImGui::PopID();
    }
    if (state.Generation == GenerationState::Running)
    {
        ImGui::TextColored(UiPalette::TextPrimary, "%s", TextOf("generation.generating"));
    }
    if (state.GenerationPending)
    {
        ImGui::TextWrapped("%s", TextOf("status.generationPending"));
    }
    if (!state.RecipeValid)
    {
        ScratchA_ = TextOf("error.invalidSettings");
        ReplaceToken(ScratchA_, "{details}", state.LastError.has_value() ? state.LastError->Message : std::string("generation"));
        ImGui::TextColored(UiPalette::Error, "%s", ScratchA_.c_str());
    }

    DrawSectionHeading("section.advancedGeneration", 0.0F);
    {
        DisabledGuard advGate(state.ReadOnly);
        if (DrawFloatFieldTable(genDraft, kAdvancedGenFloats))
        {
            genChanged = true;
        }
        DrawSectionHeading("section.galacticStructure", 0.0F);
        if (DrawFloatFieldTable(genDraft, kGalacticFloats))
        {
            genChanged = true;
        }
    }
    if (genChanged)
    {
        actions.GenerationSettings = genDraft;
    }
}

void ImGuiGeneratorView::DrawExportTab(const GeneratorViewState& state, GeneratorViewActions& actions)
{
    DrawSectionHeading("export.title", 0.0F);
    ImGui::TextUnformatted(TextOf("export.outputFolder"));
    PathToUtf8Into(state.Settings.Export.OutputFolder, PathScratch_);
    ImGui::TextColored(UiPalette::TextMuted, "%s", PathScratch_.empty() ? "" : PathScratch_.c_str());
    PushScopedId("chooseExportFolderButton");
    if (ImGui::Button(TextOf("catalog.openFolder")))
    {
        actions.Flags |= kViewActionChooseExportFolder;
    }
    DrawItemFocusOutline();
    ImGui::PopID();

    ExportDefaults exportDraft = state.Settings.Export;
    bool exportChanged = false;

    {
        PushScopedId("exportFaceSizeCombo");
        char preview[16]{};
        std::snprintf(preview, sizeof(preview), "%u", exportDraft.FaceSize);
        const bool open = ImGui::BeginCombo(TextOf("export.faceSize"), preview);
        bool itemFocused = false;
        ImVec2 rectMin{};
        ImVec2 rectMax{};
        if (open)
        {
            itemFocused = ImGui::IsItemFocused();
            rectMin = ImGui::GetItemRectMin();
            rectMax = ImGui::GetItemRectMax();
            const std::uint32_t sizes[] = {256U, 512U, 1024U, 2048U, 4096U};
            for (const std::uint32_t size : sizes)
            {
                char itemLabel[16]{};
                std::snprintf(itemLabel, sizeof(itemLabel), "%u", size);
                if (ImGui::Selectable(itemLabel, exportDraft.FaceSize == size))
                {
                    exportDraft.FaceSize = size;
                    exportChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        if (itemFocused)
        {
            DrawFocusRect(rectMin, rectMax);
        }
        ImGui::PopID();
    }

    {
        PushScopedId("exportFormatCombo");
        const bool open = ImGui::BeginCombo(TextOf("export.fileFormat"), TextOf("export.png"));
        if (open)
        {
            ImGui::Selectable(TextOf("export.png"), true);
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }

    {
        bool includeRecipe = exportDraft.IncludeRecipe;
        PushScopedId("exportIncludeRecipeBox");
        if (ImGui::Checkbox(TextOf("export.includeRecipe"), &includeRecipe))
        {
            exportDraft.IncludeRecipe = includeRecipe;
            exportChanged = true;
        }
        DrawItemFocusOutline();
        ImGui::PopID();
    }
    if (exportChanged)
    {
        actions.ExportOptions = exportDraft;
    }

    DrawSectionHeading("export.settings", 0.0F);
    {
        DisabledGuard exportGate(!state.CanExport);
        PushScopedId("startExportButton");
        const char* startLabel = state.Export == ExportJobState::Running
            ? TextOf("export.exporting")
            : TextOf("export.start");
        if (ImGui::Button(startLabel, ImVec2(ImGui::GetContentRegionAvail().x, 0.0F)))
        {
            actions.Flags |= kViewActionStartExport;
        }
        DrawItemFocusOutline();
        ImGui::PopID();
    }

    if (state.Export == ExportJobState::Running || state.Export == ExportJobState::Complete)
    {
        if (state.Export == ExportJobState::Running)
        {
            ScratchA_ = TextOf("status.exportProgress");
            char currentBuf[16]{};
            std::snprintf(currentBuf, sizeof(currentBuf), "%u", state.ExportProgressCurrent);
            ReplaceToken(ScratchA_, "{current}", currentBuf);
            ReplaceToken(ScratchA_, "{face}", FaceSuffix(state.ExportProgressFace));
            ImGui::TextWrapped("%s", ScratchA_.c_str());
        }
        else
        {
            ImGui::TextColored(UiPalette::Success, "%s", TextOf("status.exportComplete"));
        }
    }
}

void ImGuiGeneratorView::DrawPerformanceTab(
    const GeneratorViewState& state,
    const RenderStatistics& stats,
    GeneratorViewActions& actions)
{
    DrawSectionHeading("tab.performance", 0.0F);
    const float labelW = std::max(150.0F, ImGui::GetContentRegionAvail().x * 0.52F);

    char buffer[96]{};
    std::snprintf(buffer, sizeof(buffer), "%llu", static_cast<unsigned long long>(
        stats.CountsValid ? stats.CatalogStarCount : static_cast<std::uint64_t>(state.ActiveStarCount)));
    LabelValueRow("performance.catalogStars", buffer, labelW);

    if (stats.CountsValid && stats.VisibleCountValid)
    {
        std::snprintf(buffer, sizeof(buffer), "%llu", static_cast<unsigned long long>(stats.VisibleStarCount));
        LabelValueRow("performance.visibleStars", buffer, labelW);
    }

    std::snprintf(buffer, sizeof(buffer), "%u x %u", stats.TargetWidth, stats.TargetHeight);
    LabelValueRow("performance.resolution", buffer, labelW);

    if (stats.CpuGenerationTimeValid)
    {
        std::snprintf(buffer, sizeof(buffer), "%.1f ms", stats.CpuGenerationTimeMs);
        LabelValueRow("performance.cpuGeneration", buffer, labelW);
    }

    if (stats.FrameTimeValid)
    {
        std::snprintf(buffer, sizeof(buffer), "%.2f ms", stats.FrameTimeMs);
        LabelValueRow("performance.frameTime", buffer, labelW);
        std::snprintf(buffer, sizeof(buffer), "%.1f", stats.FramesPerSecond);
        LabelValueRow("performance.fps", buffer, labelW);
    }
    if (stats.GpuTotalTimeValid)
    {
        std::snprintf(buffer, sizeof(buffer), "%.2f ms", stats.GpuTotalTimeMs);
        LabelValueRow("performance.gpuTotal", buffer, labelW);
        const char* passIds[] = {
            "performance.starSplat",
            "performance.bloomPrefilter",
            "performance.horizontalBlur",
            "performance.verticalBlur",
            "performance.upscale",
            "performance.composite"};
            for (std::size_t i = 0; i < 6U && i < stats.PassGpuTimeMs.size(); ++i)
        {
            if (stats.PassGpuTimeValid[i])
            {
                std::snprintf(buffer, sizeof(buffer), "%.2f ms", stats.PassGpuTimeMs[i]);
                LabelValueRow(passIds[i], buffer, labelW);
            }
        }
    }

    bool appChanged = false;
    ApplicationSettings appDraft = actions.ApplicationSettings.value_or(state.Settings);
    bool gpuTimings = appDraft.GpuTimings;
    PushScopedId("performanceGpuTimingsBox");
    if (ImGui::Checkbox(TextOf("performance.gpuTimings"), &gpuTimings))
    {
        appDraft.GpuTimings = gpuTimings;
        appChanged = true;
    }
    DrawItemFocusOutline();
    ImGui::PopID();
    if (appChanged)
    {
        actions.ApplicationSettings = appDraft;
    }

    PushScopedId("performanceResetButton");
    if (ImGui::Button(TextOf("performance.reset"), ImVec2(ImGui::GetContentRegionAvail().x, 0.0F)))
    {
        actions.Flags |= kViewActionResetStatistics;
    }
    DrawItemFocusOutline();
    ImGui::PopID();
}

void ImGuiGeneratorView::DrawSettingsPanel(
    const GeneratorViewState& state,
    const RenderStatistics& stats,
    const GeneratorLayout& layout,
    GeneratorViewActions& actions)
{
    if (!state.UiVisible)
    {
        return;
    }

    const GeneratorRect& rect = layout.Panel;
    ImGui::SetNextWindowPos(ImVec2(rect.Left, rect.Top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(rect.Right - rect.Left, rect.Bottom - rect.Top), ImGuiCond_Always);
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("##settingsPanel", nullptr, flags))
    {
        const float contentHeight = ImGui::GetContentRegionAvail().y;
        const ImVec2 savedCursor = ImGui::GetCursorPos();
        const ImVec2 windowPos = ImGui::GetWindowPos();
        const float panelWindowWidth = ImGui::GetWindowWidth();

        if (ImGui::BeginTabBar("##generatorTabs", ImGuiTabBarFlags_None))
        {
            const ImGuiTabItemFlags flagsForStarfield =
                (TabSelectPending_ && ActiveTab_ == GeneratorViewTab::Starfield)
                    ? ImGuiTabItemFlags_SetSelected
                    : ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem(TextOf("tab.starfield"), nullptr, flagsForStarfield))
            {
                ActiveTab_ = GeneratorViewTab::Starfield;
                DrawStarfieldTab(state, actions);
                ImGui::EndTabItem();
            }
            const ImGuiTabItemFlags flagsForExport =
                (TabSelectPending_ && ActiveTab_ == GeneratorViewTab::Export)
                    ? ImGuiTabItemFlags_SetSelected
                    : ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem(TextOf("tab.export"), nullptr, flagsForExport))
            {
                ActiveTab_ = GeneratorViewTab::Export;
                DrawExportTab(state, actions);
                ImGui::EndTabItem();
            }
            const ImGuiTabItemFlags flagsForPerf =
                (TabSelectPending_ && ActiveTab_ == GeneratorViewTab::Performance)
                    ? ImGuiTabItemFlags_SetSelected
                    : ImGuiTabItemFlags_None;
            if (ImGui::BeginTabItem(TextOf("tab.performance"), nullptr, flagsForPerf))
            {
                ActiveTab_ = GeneratorViewTab::Performance;
                DrawPerformanceTab(state, stats, actions);
                ImGui::EndTabItem();
            }
            TabSelectPending_ = false;
            ImGui::EndTabBar();
        }

        ImGui::SetCursorPos(ImVec2(0.0F, 0.0F));
        ImGui::InvisibleButton("##panelWidthSplitter", ImVec2(8.0F, std::max(16.0F, contentHeight)));
        const bool splitterActive = ImGui::IsItemActive();
        const bool splitterHovered = ImGui::IsItemHovered();
        const ImU32 gripColor = ImGui::GetColorU32((splitterActive || splitterHovered) ? UiPalette::Accent : UiPalette::Border);
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(windowPos.x + 2.0F, windowPos.y + 4.0F),
            ImVec2(windowPos.x + 4.0F, windowPos.y + std::max(8.0F, contentHeight)),
            gripColor);
        if (splitterActive)
        {
            const float newWidth = PanelWidthPx_ + ImGui::GetIO().MouseDelta.x;
            SetPanelWidth(newWidth);
            ApplicationSettings updated = actions.ApplicationSettings.value_or(state.Settings);
            updated.Window.SettingsPanelWidth = static_cast<int>(std::lround(PanelWidthPx_));
            actions.ApplicationSettings = updated;
        }
        ImGui::SetCursorPos(savedCursor);
        (void)panelWindowWidth;
    }
    ImGui::End();
}

void ImGuiGeneratorView::Draw(
    const GeneratorViewState& state,
    const RenderStatistics& stats,
    GeneratorViewActions& actions)
{
    const ImVec2 displaySize = ImGui::GetMainViewport()->Size;
    DrawMenuBar(state, actions);

    const float effectiveScale = ImGui::GetStyle().FontScaleMain * ImGui::GetStyle().FontScaleDpi;
    const float statusHeight = StatusBarHeightPx * effectiveScale;
    const GeneratorLayout layout = ComputeGeneratorLayout(
        displaySize.x,
        displaySize.y,
        MenuBarHeightActual_,
        statusHeight,
        PanelWidthPx_,
        state.UiVisible);
    LastViewportRect_ = layout.Viewport;

    if (state.UiVisible)
    {
        DrawSettingsPanel(state, stats, layout, actions);
        DrawStatusBar(state, layout.Status, statusHeight);
    }
    DrawToast(state, layout);
    DrawModals(state, layout, actions);
}
} // namespace TheStars
