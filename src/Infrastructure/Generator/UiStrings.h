#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace TheStars
{
struct UiString
{
    const char* Id;
    const char* Text;
};

inline constexpr std::size_t UiStringCount = 184;

std::span<const UiString> AllUiStrings() noexcept;
const UiString* FindUiString(std::string_view id) noexcept;
}
