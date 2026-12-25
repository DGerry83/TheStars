#include "ImGuiStyle.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace TheStars
{
namespace
{
constexpr char kRegularFontName[] = "TheStars.SegoeUI.Regular";
constexpr char kSemiboldFontName[] = "TheStars.SegoeUI.Semibold";

class ScopedCurrentContext final
{
public:
    explicit ScopedCurrentContext(ImGuiContext* target) noexcept
        : Previous_(ImGui::GetCurrentContext())
    {
        ImGui::SetCurrentContext(target);
    }

    ~ScopedCurrentContext()
    {
        ImGui::SetCurrentContext(Previous_);
    }

    ScopedCurrentContext(const ScopedCurrentContext&) = delete;
    ScopedCurrentContext& operator=(const ScopedCurrentContext&) = delete;

private:
    ImGuiContext* Previous_;
};

bool IsValidScaleFactor(float value) noexcept
{
    return std::isfinite(value) && value > 0.0F;
}

bool WideToUtf8(const std::wstring& wide, std::string& outUtf8)
{
    const int needed = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
    {
        return false;
    }
    outUtf8.resize(static_cast<std::size_t>(needed));
    const int written = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), outUtf8.data(), needed, nullptr, nullptr);
    if (written != needed)
    {
        outUtf8.clear();
        return false;
    }
    return true;
}

void FillPalette(ImGuiStyle& style)
{
    style.Colors[ImGuiCol_Text] = UiPalette::TextPrimary;
    style.Colors[ImGuiCol_TextDisabled] = UiPalette::TextMuted;
    style.Colors[ImGuiCol_WindowBg] = UiPalette::Panel;
    style.Colors[ImGuiCol_ChildBg] = UiPalette::Panel;
    style.Colors[ImGuiCol_PopupBg] = UiPalette::Panel;
    style.Colors[ImGuiCol_Border] = UiPalette::Border;
    style.Colors[ImGuiCol_BorderShadow] = ImVec4(0.0F, 0.0F, 0.0F, 0.0F);
    style.Colors[ImGuiCol_FrameBg] = UiPalette::Widget;
    style.Colors[ImGuiCol_FrameBgHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_FrameBgActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_TitleBg] = UiPalette::Widget;
    style.Colors[ImGuiCol_TitleBgActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_TitleBgCollapsed] = UiPalette::Widget;
    style.Colors[ImGuiCol_MenuBarBg] = UiPalette::Widget;
    style.Colors[ImGuiCol_ScrollbarBg] = UiPalette::Panel;
    style.Colors[ImGuiCol_ScrollbarGrab] = UiPalette::Widget;
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_ScrollbarGrabActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_CheckMark] = UiPalette::TextPrimary;
    style.Colors[ImGuiCol_CheckboxSelectedBg] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_SliderGrab] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_SliderGrabActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_Button] = UiPalette::Widget;
    style.Colors[ImGuiCol_ButtonHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_ButtonActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_Header] = UiPalette::Widget;
    style.Colors[ImGuiCol_HeaderHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_HeaderActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_Separator] = UiPalette::Border;
    style.Colors[ImGuiCol_SeparatorHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_SeparatorActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_ResizeGrip] = UiPalette::Widget;
    style.Colors[ImGuiCol_ResizeGripHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_ResizeGripActive] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_InputTextCursor] = UiPalette::TextPrimary;
    style.Colors[ImGuiCol_TabHovered] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_Tab] = UiPalette::Widget;
    style.Colors[ImGuiCol_TabSelected] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_TabSelectedOverline] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_TabDimmed] = UiPalette::Panel;
    style.Colors[ImGuiCol_TabDimmedSelected] = UiPalette::Widget;
    style.Colors[ImGuiCol_TabDimmedSelectedOverline] = UiPalette::Border;
    style.Colors[ImGuiCol_PlotLines] = UiPalette::TextMuted;
    style.Colors[ImGuiCol_PlotLinesHovered] = UiPalette::Accent;
    style.Colors[ImGuiCol_PlotHistogram] = UiPalette::WidgetHover;
    style.Colors[ImGuiCol_PlotHistogramHovered] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_TableHeaderBg] = UiPalette::Widget;
    style.Colors[ImGuiCol_TableBorderStrong] = UiPalette::Border;
    style.Colors[ImGuiCol_TableBorderLight] = UiPalette::Border;
    style.Colors[ImGuiCol_TableRowBg] = UiPalette::Panel;
    style.Colors[ImGuiCol_TableRowBgAlt] = UiPalette::Widget;
    style.Colors[ImGuiCol_TextLink] = UiPalette::Accent;
    style.Colors[ImGuiCol_TextSelectedBg] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_TreeLines] = UiPalette::Border;
    style.Colors[ImGuiCol_DragDropTarget] = UiPalette::Accent;
    style.Colors[ImGuiCol_DragDropTargetBg] = UiPalette::WidgetActive;
    style.Colors[ImGuiCol_UnsavedMarker] = UiPalette::Warning;
    style.Colors[ImGuiCol_NavCursor] = UiPalette::Focus;
    style.Colors[ImGuiCol_NavWindowingHighlight] = UiPalette::Focus;
    style.Colors[ImGuiCol_NavWindowingDimBg] = UiPaletteDetail::SrgbBytes(0x00, 0x00, 0x00, 0.5F);
    style.Colors[ImGuiCol_ModalWindowDimBg] = UiPaletteDetail::SrgbBytes(0x00, 0x00, 0x00, 0.5F);
}
}

bool IsSupportedUiScalePercent(std::uint32_t uiScalePercent) noexcept
{
    for (const std::uint32_t supported : SupportedUiScalePercent)
    {
        if (supported == uiScalePercent)
        {
            return true;
        }
    }
    return false;
}

Result<ImGuiStyle> BuildGeneratorStyle(std::uint32_t uiScalePercent, float dpiScale)
{
    if (!IsSupportedUiScalePercent(uiScalePercent))
    {
        return Result<ImGuiStyle>::Failure(Error{
            ErrorCode::InvalidInput,
            "UI scale must be one of 100, 125, 150, or 200 percent",
            std::nullopt,
            "uiScale"});
    }
    if (!IsValidScaleFactor(dpiScale))
    {
        return Result<ImGuiStyle>::Failure(Error{
            ErrorCode::InvalidInput,
            "DPI scale must be finite and positive",
            std::nullopt,
            "dpiScale"});
    }

    const float uiScaleFactor = static_cast<float>(uiScalePercent) / 100.0F;
    const float effectiveScale = uiScaleFactor * dpiScale;
    const float frameVerticalPadding = (UiControlHeightPx - UiFontSizePx) * 0.5F;

    ImGuiStyle style;
    style.FontSizeBase = UiFontSizePx;
    style.FontScaleMain = uiScaleFactor;
    style.FontScaleDpi = dpiScale;
    style.Alpha = 1.0F;
    style.DisabledAlpha = 1.0F;

    style.WindowPadding = ImVec2(UiBaseSpacingPx * effectiveScale, UiBaseSpacingPx * effectiveScale);
    style.WindowRounding = UiRoundingPx * effectiveScale;
    style.WindowBorderSize = UiBorderThicknessPx;
    style.ChildRounding = UiRoundingPx * effectiveScale;
    style.ChildBorderSize = UiBorderThicknessPx;
    style.PopupRounding = UiRoundingPx * effectiveScale;
    style.PopupBorderSize = UiBorderThicknessPx;
    style.FramePadding = ImVec2(UiBaseSpacingPx * effectiveScale, frameVerticalPadding * effectiveScale);
    style.FrameRounding = UiRoundingPx * effectiveScale;
    style.FrameBorderSize = UiBorderThicknessPx;
    style.ItemSpacing = ImVec2(UiBaseSpacingPx * effectiveScale, UiBaseSpacingPx * effectiveScale);
    style.ItemInnerSpacing = ImVec2(4.0F * effectiveScale, 4.0F * effectiveScale);
    style.CellPadding = ImVec2(4.0F * effectiveScale, 4.0F * effectiveScale);
    style.IndentSpacing = (2.0F * UiBaseSpacingPx) * effectiveScale;
    style.GrabRounding = UiRoundingPx * effectiveScale;
    style.TabRounding = UiRoundingPx * effectiveScale;
    style.TabBorderSize = UiBorderThicknessPx;
    style.TabBarBorderSize = UiBorderThicknessPx;
    style.ScrollbarRounding = UiRoundingPx * effectiveScale;
    style.SeparatorSize = UiBorderThicknessPx;
    style.SeparatorTextBorderSize = UiBorderThicknessPx;
    style.WindowTitleAlign = ImVec2(0.0F, 0.5F);
    style.ButtonTextAlign = ImVec2(0.0F, 0.5F);
    style.SelectableTextAlign = ImVec2(0.0F, 0.0F);
    style.SeparatorTextAlign = ImVec2(0.0F, 0.5F);

    FillPalette(style);
    return Result<ImGuiStyle>::Success(style);
}

Result<None> ApplyGeneratorStyle(ImGuiStyle& targetStyle, std::uint32_t uiScalePercent, float dpiScale)
{
    auto built = BuildGeneratorStyle(uiScalePercent, dpiScale);
    if (!built.HasValue())
    {
        return Result<None>::Failure(built.Error());
    }
    targetStyle = built.Value();
    return Result<None>::Success();
}

Result<None> ApplyGeneratorStyle(ImGuiContext& context, std::uint32_t uiScalePercent, float dpiScale)
{
    auto built = BuildGeneratorStyle(uiScalePercent, dpiScale);
    if (!built.HasValue())
    {
        return Result<None>::Failure(built.Error());
    }

    ScopedCurrentContext scope(&context);
    ImGui::GetStyle() = built.Value();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigNavCursorVisibleAuto = true;
    io.ConfigNavCursorVisibleAlways = false;
    return Result<None>::Success();
}

Result<GeneratorFonts> LoadGeneratorFonts(ImGuiContext& context)
{
    ScopedCurrentContext scope(&context);
    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts == nullptr)
    {
        return Result<GeneratorFonts>::Failure(Error{
            ErrorCode::RenderInitializationFailed,
            "ImGui font atlas is unavailable",
            std::nullopt,
            "fontAtlas"});
    }
    if (io.Fonts->Locked)
    {
        return Result<GeneratorFonts>::Failure(Error{
            ErrorCode::RenderInitializationFailed,
            "Cannot load generator fonts while the ImGui font atlas is locked",
            std::nullopt,
            "fontAtlas"});
    }

    ImFont* regular = nullptr;
    ImFont* semibold = nullptr;
    for (ImFont* font : io.Fonts->Fonts)
    {
        if (font == nullptr)
        {
            continue;
        }
        if (std::strcmp(font->GetDebugName(), kRegularFontName) == 0)
        {
            regular = font;
        }
        else if (std::strcmp(font->GetDebugName(), kSemiboldFontName) == 0)
        {
            semibold = font;
        }
    }

    if (regular != nullptr && semibold != nullptr)
    {
        io.FontDefault = regular;
        ImGui::GetStyle().FontSizeBase = UiFontSizePx;
        return Result<GeneratorFonts>::Success(GeneratorFonts{regular, semibold});
    }

    wchar_t windowsDirectory[MAX_PATH]{};
    const UINT length = GetWindowsDirectoryW(windowsDirectory, MAX_PATH);
    if (length == 0U || length >= MAX_PATH)
    {
        return Result<GeneratorFonts>::Failure(Error{
            ErrorCode::RenderInitializationFailed,
            "GetWindowsDirectoryW failed while resolving Segoe UI fonts",
            std::nullopt,
            "windowsDirectory",
            std::nullopt,
            static_cast<std::int64_t>(GetLastError())});
    }

    const std::wstring fontsDirectory(windowsDirectory, length);
    const std::wstring regularPathWide = fontsDirectory + L"\\Fonts\\segoeui.ttf";
    const std::wstring semiboldPathWide = fontsDirectory + L"\\Fonts\\seguisb.ttf";

    ImFontConfig config;
    config.Flags = ImFontFlags_NoLoadError;
    config.FontDataOwnedByAtlas = true;

    if (regular == nullptr)
    {
        std::string regularPathUtf8;
        if (!WideToUtf8(regularPathWide, regularPathUtf8))
        {
            return Result<GeneratorFonts>::Failure(Error{
                ErrorCode::RenderInitializationFailed,
                "Failed to convert Segoe UI regular font path to UTF-8",
                std::filesystem::path(regularPathWide),
                "fontPath"});
        }
        std::snprintf(config.Name, sizeof(config.Name), "%s", kRegularFontName);
        regular = io.Fonts->AddFontFromFileTTF(regularPathUtf8.c_str(), UiFontSizePx, &config);
        if (regular == nullptr)
        {
            return Result<GeneratorFonts>::Failure(Error{
                ErrorCode::RenderInitializationFailed,
                "Failed to load Segoe UI regular font (segoeui.ttf) at 16 px",
                std::filesystem::path(regularPathWide),
                "font"});
        }
    }

    if (semibold == nullptr)
    {
        std::string semiboldPathUtf8;
        if (!WideToUtf8(semiboldPathWide, semiboldPathUtf8))
        {
            return Result<GeneratorFonts>::Failure(Error{
                ErrorCode::RenderInitializationFailed,
                "Failed to convert Segoe UI semibold font path to UTF-8",
                std::filesystem::path(semiboldPathWide),
                "fontPath"});
        }
        std::snprintf(config.Name, sizeof(config.Name), "%s", kSemiboldFontName);
        semibold = io.Fonts->AddFontFromFileTTF(semiboldPathUtf8.c_str(), UiFontSizePx, &config);
        if (semibold == nullptr)
        {
            return Result<GeneratorFonts>::Failure(Error{
                ErrorCode::RenderInitializationFailed,
                "Failed to load Segoe UI semibold font (seguisb.ttf) at 16 px",
                std::filesystem::path(semiboldPathWide),
                "font"});
        }
    }

    io.FontDefault = regular;
    ImGui::GetStyle().FontSizeBase = UiFontSizePx;
    return Result<GeneratorFonts>::Success(GeneratorFonts{regular, semibold});
}
}
