#pragma once

#include "TheStars/Core/Result.h"

#include <imgui.h>

#include <array>
#include <cstdint>

namespace TheStars
{
inline constexpr std::array<std::uint32_t, 4> SupportedUiScalePercent{100U, 125U, 150U, 200U};
inline constexpr std::uint32_t DefaultUiScalePercent = 100U;

inline constexpr float UiFontSizePx = 16.0F;
inline constexpr float UiControlHeightPx = 28.0F;
inline constexpr float UiBaseSpacingPx = 8.0F;
inline constexpr float UiRoundingPx = 4.0F;
inline constexpr float UiBorderThicknessPx = 1.0F;
inline constexpr float FocusOutlineThicknessPx = 1.0F;

inline constexpr float MenuBarHeightPx = 28.0F;
inline constexpr float StatusBarHeightPx = 24.0F;
inline constexpr float SettingsPanelDefaultWidthPx = 380.0F;
inline constexpr float SettingsPanelMinWidthPx = 320.0F;
inline constexpr float SettingsPanelMaxWidthPx = 520.0F;

inline constexpr std::uint32_t HoverTransitionMs = 80U;
inline constexpr std::uint32_t ModalFadeMs = 100U;
inline constexpr std::uint32_t SuccessToastDurationMs = 5000U;

namespace UiPaletteDetail
{
constexpr ImVec4 SrgbBytes(int r, int g, int b, float alpha = 1.0F) noexcept
{
    return ImVec4(
        static_cast<float>(r) / 255.0F,
        static_cast<float>(g) / 255.0F,
        static_cast<float>(b) / 255.0F,
        alpha);
}
}

namespace UiPalette
{
inline constexpr ImVec4 Viewport = UiPaletteDetail::SrgbBytes(0x00, 0x00, 0x00);
inline constexpr ImVec4 Panel = UiPaletteDetail::SrgbBytes(0x16, 0x1A, 0x1F);
inline constexpr ImVec4 Border = UiPaletteDetail::SrgbBytes(0x30, 0x39, 0x44);
inline constexpr ImVec4 Widget = UiPaletteDetail::SrgbBytes(0x25, 0x2B, 0x33);
inline constexpr ImVec4 WidgetHover = UiPaletteDetail::SrgbBytes(0x35, 0x40, 0x4C);
inline constexpr ImVec4 WidgetActive = UiPaletteDetail::SrgbBytes(0x4A, 0x64, 0x72);
inline constexpr ImVec4 TextPrimary = UiPaletteDetail::SrgbBytes(0xE6, 0xEA, 0xF0);
inline constexpr ImVec4 TextMuted = UiPaletteDetail::SrgbBytes(0x9A, 0xA4, 0xB2);
inline constexpr ImVec4 Accent = UiPaletteDetail::SrgbBytes(0x9A, 0xCD, 0x32);
inline constexpr ImVec4 Warning = UiPaletteDetail::SrgbBytes(0xFF, 0xB4, 0x54);
inline constexpr ImVec4 Error = UiPaletteDetail::SrgbBytes(0xFF, 0x6B, 0x6B);
inline constexpr ImVec4 Success = UiPaletteDetail::SrgbBytes(0x67, 0xC5, 0x87);
inline constexpr ImVec4 Focus = UiPaletteDetail::SrgbBytes(0xE6, 0xEA, 0xF0);
}

struct GeneratorFonts
{
    ImFont* Regular = nullptr;
    ImFont* Semibold = nullptr;

    bool operator==(const GeneratorFonts&) const = default;
};

bool IsSupportedUiScalePercent(std::uint32_t uiScalePercent) noexcept;
Result<ImGuiStyle> BuildGeneratorStyle(std::uint32_t uiScalePercent, float dpiScale);
Result<None> ApplyGeneratorStyle(ImGuiStyle& targetStyle, std::uint32_t uiScalePercent, float dpiScale);
Result<None> ApplyGeneratorStyle(ImGuiContext& context, std::uint32_t uiScalePercent, float dpiScale);
Result<GeneratorFonts> LoadGeneratorFonts(ImGuiContext& context);
}
