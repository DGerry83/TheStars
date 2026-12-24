#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace TheStars
{
enum class SettingValueType
{
    Float = 0,
    Integer = 1,
    Boolean = 2,
    Enumeration = 3
};

struct SettingDescriptor
{
    // Canonical (stored) values and bounds are used for validation; Ui* values drive display widgets.
    // Boolean values use 0.0 and 1.0. Enum descriptors list allowed underlying integer values in EnumValues.
    const char* Id = "";
    SettingValueType Type = SettingValueType::Float;
    double DefaultValue = 0.0;
    double Minimum = 0.0;
    double Maximum = 0.0;
    double UiDefaultValue = 0.0;
    double UiMinimum = 0.0;
    double UiMaximum = 0.0;
    const char* Unit = "";
    bool RequiresRegeneration = false;
    const char* UiStringId = "";
    std::array<std::int64_t, 5> EnumValues{};
    std::size_t EnumValueCount = 0;

    bool operator==(const SettingDescriptor&) const = default;
};

std::span<const SettingDescriptor> AllSettingDescriptors() noexcept;
const SettingDescriptor* FindSettingDescriptor(std::string_view id) noexcept;
}
